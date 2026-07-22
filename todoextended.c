/* =========================================================================
 * todo.c  --  Extended To-Do List Manager
 * =========================================================================
 *
 * This file takes the simple to-do list manager built in Chapters 1-8 and
 * applies every extension suggested in Chapter 9:
 *
 *   9.1  Input validation on scanf()
 *   9.2  Editing an existing task's description
 *   9.3  Sorting and filtering the task list
 *   9.4  Robust, ever-increasing task IDs (a separate nextId counter)
 *   9.5  A binary file format instead of a text file
 *   9.6  Dynamic memory (malloc/realloc) instead of a fixed-size array
 *   9.7  Command-line arguments as an alternative to the interactive menu
 *
 * Every section below is labelled with the chapter/section number it
 * implements, so you can trace each change back to the book. Comments are
 * intentionally verbose -- the goal is to teach, not just to compile.
 * ========================================================================= */

#include <stdio.h>
#include <string.h>
#include <stdlib.h>   /* malloc, realloc, free, atoi */
#include <ctype.h>    /* isspace, used by the input-validation helpers */

/* -------------------------------------------------------------------------
 * Constants
 * ---------------------------------------------------------------------- */

/* There is no more MAX_TASKS! (see section 9.6). Instead we start with a
 * small capacity and grow the array with realloc() as needed. This constant
 * is only the *initial* capacity and the amount we grow by each time we
 * run out of room -- it is a starting point, not a hard ceiling. */
#define INITIAL_CAPACITY 4

/* Section 9.5: we now save to a binary file instead of a text file. Binary
 * files are conventionally given a different extension so nobody tries to
 * open them in a text editor by mistake. */
#define FILENAME "tasks.bin"

/* Maximum length of a task description, unchanged from earlier chapters. */
#define DESCRIPTION_LEN 100

/* -------------------------------------------------------------------------
 * The Task struct (unchanged from Chapter 3/6 -- still just three fields)
 * ---------------------------------------------------------------------- */
typedef struct {
    int  id;
    char description[DESCRIPTION_LEN];
    int  isComplete;
} Task;

/* -------------------------------------------------------------------------
 * Global storage (Section 9.6: now a pointer + capacity, not a fixed array)
 * ---------------------------------------------------------------------- */
static Task *tasks = NULL;      /* pointer to a heap-allocated array of Task */
static int   taskCount = 0;     /* how many tasks are currently in use      */
static int   taskCapacity = 0;  /* how many tasks we currently have room for */

/* Section 9.4: nextId only ever increases. It is no longer derived from
 * taskCount (which would let IDs be reused after a delete), and it is
 * saved to and loaded from disk right alongside the tasks themselves. */
static int nextId = 1;

/* Filter values used by listTasks() -- see section 9.3. */
typedef enum {
    FILTER_ALL,
    FILTER_INCOMPLETE,
    FILTER_COMPLETE
} ListFilter;

/* -------------------------------------------------------------------------
 * Function prototypes
 * ---------------------------------------------------------------------- */

/* Dynamic memory management (9.6) */
static void initTasks(void);
static void ensureCapacity(void);
static void freeTasks(void);

/* Persistence (9.5, 9.4 -- nextId is now part of the saved file) */
static void loadTasks(void);
static void saveTasks(void);

/* Core task operations (Chapters 6-7, extended in 9.2/9.4) */
static void addTask(const char *description);
static void listTasks(ListFilter filter);
static void completeTask(int id);
static void editTask(int id, const char *newDescription);   /* 9.2 */
static void deleteTask(int id);

/* Sorting (9.3) */
static void sortTasksByDescription(void);
static void sortTasksByCompletionStatus(void);

/* Input validation helpers (9.1) */
static int  readValidatedInt(const char *prompt);
static void readValidatedLine(const char *prompt, char *buffer, size_t bufferSize);

/* Menu / interactive mode */
static void showMenu(void);
static void runInteractiveMode(void);

/* Command-line mode (9.7) */
static int  runCommandLineMode(int argc, char *argv[]);
static void printUsage(const char *programName);

/* =========================================================================
 * SECTION 9.6: Dynamic memory management
 * ========================================================================= */

/* Allocates the initial block of memory for the tasks array. Called once,
 * right at the start of main(), before loadTasks() needs anywhere to put
 * the tasks it reads from disk. */
static void initTasks(void) {
    taskCapacity = INITIAL_CAPACITY;
    tasks = malloc(sizeof(Task) * taskCapacity);

    if (tasks == NULL) {
        /* malloc() returns NULL if the allocation fails (e.g. the system
         * is out of memory). There is nothing sensible we can do without
         * anywhere to store tasks, so we print an error and exit. */
        fprintf(stderr, "Fatal error: could not allocate memory for tasks.\n");
        exit(1);
    }
}

/* Called before every insertion. If the array is full, this doubles its
 * capacity using realloc(). Doubling (rather than growing by a fixed
 * amount) keeps the *average* cost of adding a task low, because large
 * arrays are resized less and less often relative to their size. */
static void ensureCapacity(void) {
    if (taskCount < taskCapacity) {
        return; /* still room -- nothing to do */
    }

    int newCapacity = taskCapacity * 2;
    Task *newBlock = realloc(tasks, sizeof(Task) * newCapacity);

    if (newBlock == NULL) {
        /* IMPORTANT: if realloc() fails, it returns NULL but leaves the
         * ORIGINAL block untouched. We must not overwrite `tasks` with
         * NULL here, or we would leak the original memory and crash the
         * next time we tried to use it. We simply report the failure and
         * keep running with the existing (still full) array. */
        fprintf(stderr, "Warning: could not grow task storage. "
                         "Task list is full for now.\n");
        return;
    }

    tasks = newBlock;
    taskCapacity = newCapacity;
}

/* Releases the heap memory used by the tasks array. Called once, right
 * before the program exits, so tools like valgrind report a clean run
 * with no memory leaks. */
static void freeTasks(void) {
    free(tasks);
    tasks = NULL;
    taskCount = 0;
    taskCapacity = 0;
}

/* =========================================================================
 * SECTION 9.5 + 9.4: Binary persistence, including the nextId counter
 * ========================================================================= */

/* File layout of tasks.bin, in order:
 *
 *   [ int   nextId    ]   <- section 9.4: must survive between runs
 *   [ int   taskCount ]   <- how many Task records follow
 *   [ Task  tasks[0]  ]
 *   [ Task  tasks[1]  ]
 *   ...
 *   [ Task  tasks[taskCount - 1] ]
 *
 * Unlike the old text file, there is no natural "one line per task"
 * structure to count entries from, so we write taskCount explicitly at
 * the front of the file so loadTasks() knows how many Task structs to
 * read back.
 */

static void saveTasks(void) {
    /* "wb" = write, binary mode. On Windows, binary mode matters: text
     * mode ("w") can silently translate byte sequences (like \n <-> \r\n),
     * which would corrupt raw struct data that isn't actually text. */
    FILE *file = fopen(FILENAME, "wb");
    if (file == NULL) {
        printf("Error: could not open %s for writing.\n", FILENAME);
        return;
    }

    fwrite(&nextId, sizeof(int), 1, file);
    fwrite(&taskCount, sizeof(int), 1, file);

    /* One fwrite() call writes the whole array of structs at once --
     * much faster than looping and writing one field at a time, because
     * struct layout in memory is already contiguous. */
    fwrite(tasks, sizeof(Task), taskCount, file);

    fclose(file);
}

static void loadTasks(void) {
    /* "rb" = read, binary mode -- see the note above about why binary
     * mode matters here, especially on Windows. */
    FILE *file = fopen(FILENAME, "rb");
    if (file == NULL) {
        /* No save file yet -- perfectly normal on first run. Start fresh
         * with an empty list and IDs beginning at 1. */
        taskCount = 0;
        nextId = 1;
        return;
    }

    int savedCount = 0;

    /* Read the header fields first. We check the return value of fread()
     * (it reports how many *items* were fully read) so a truncated or
     * corrupt file doesn't leave nextId/savedCount holding garbage. */
    if (fread(&nextId, sizeof(int), 1, file) != 1 ||
        fread(&savedCount, sizeof(int), 1, file) != 1) {
        printf("Warning: %s appears to be corrupted. Starting empty.\n", FILENAME);
        fclose(file);
        taskCount = 0;
        nextId = 1;
        return;
    }

    /* Make sure our dynamic array actually has room for everything the
     * file claims to contain before we try to read it in. taskCount is
     * temporarily set equal to taskCapacity so ensureCapacity() (which
     * only grows once taskCount has caught up to taskCapacity) is willing
     * to keep doubling the array on each pass through this loop. */
    while (taskCapacity < savedCount) {
        int capacityBeforeGrow = taskCapacity;
        taskCount = taskCapacity; /* trick ensureCapacity() into growing */
        ensureCapacity();

        /* Safety valve: if ensureCapacity() could not grow (out of
         * memory), capacity will be unchanged from before the call --
         * stop here rather than loop forever or read past the array. */
        if (taskCapacity == capacityBeforeGrow) {
            break;
        }
    }
    taskCount = 0; /* restore -- the real count is set below from fread() */

    int actuallyToRead = savedCount;
    if (actuallyToRead > taskCapacity) {
        actuallyToRead = taskCapacity; /* don't read past what we could allocate */
    }

    taskCount = (int)fread(tasks, sizeof(Task), (size_t)actuallyToRead, file);

    fclose(file);
}

/* =========================================================================
 * SECTION 9.1: Input validation helpers
 * ========================================================================= */

/* A small helper used by both validation functions below: it drains
 * (throws away) the rest of the current input line. This is essential
 * after a failed scanf("%d", ...), because the bad characters (like the
 * "a" in "abc") are left sitting in the input buffer -- without clearing
 * them, the very next scanf() call would immediately fail again on the
 * same leftover text, potentially forever. */
static void clearInputLine(void) {
    int c;
    while ((c = getchar()) != '\n' && c != EOF) {
        /* discard */
    }
}

/* Repeatedly prompts until the user types a valid integer, then returns
 * it. This directly implements the section 9.1 exercise: check the
 * return value of scanf (it tells you how many values were successfully
 * read) and re-prompt if it doesn't match what you expected. */
static int readValidatedInt(const char *prompt) {
    int value;
    int scanResult;

    while (1) {
        printf("%s", prompt);

        /* scanf("%d", ...) returns the number of successfully matched
         * items -- here that should be exactly 1. If the user typed
         * non-numeric text, scanf() leaves `value` untouched and returns
         * 0 (or EOF if input ended entirely). */
        scanResult = scanf("%d", &value);

        if (scanResult == 1) {
            clearInputLine(); /* discard any trailing junk on the line */
            return value;
        }

        if (scanResult == EOF) {
            /* Input stream closed (e.g. Ctrl+D). There's nothing more we
             * can read, so exit cleanly rather than loop forever. */
            printf("\nInput ended unexpectedly. Exiting.\n");
            freeTasks();
            exit(1);
        }

        /* scanResult was 0: the input didn't look like a number at all.
         * Clear the bad text out of the buffer and ask again. */
        printf("That doesn't look like a number. Please try again.\n");
        clearInputLine();
    }
}

/* Repeatedly prompts until the user types a non-empty line of text (up to
 * bufferSize - 1 characters), then copies it into `buffer`. Used for task
 * descriptions, where an empty entry is almost certainly a mistake. */
static void readValidatedLine(const char *prompt, char *buffer, size_t bufferSize) {
    while (1) {
        printf("%s", prompt);

        /* The leading space in the format string tells scanf() to skip
         * any leftover whitespace (such as the newline left behind by a
         * previous %d read) before it starts matching %99[^\n]. The width
         * (bufferSize - 1) leaves room for the terminating '\0'. */
        char format[32];
        snprintf(format, sizeof(format), " %%%zu[^\n]", bufferSize - 1);

        int scanResult = scanf(format, buffer);

        if (scanResult == EOF) {
            printf("\nInput ended unexpectedly. Exiting.\n");
            freeTasks();
            exit(1);
        }

        if (scanResult == 1 && buffer[0] != '\0') {
            clearInputLine();
            return;
        }

        printf("Description cannot be empty. Please try again.\n");
        clearInputLine();
    }
}

/* =========================================================================
 * Core task operations
 * ========================================================================= */

/* Section 9.4: newId now comes from the ever-increasing nextId counter,
 * not from taskCount + 1. That means IDs stay unique for the life of the
 * to-do list even after several deletions, instead of just reflecting the
 * task's current position in the array. */
static void addTask(const char *description) {
    ensureCapacity(); /* section 9.6: grow the array first if it's full */

    int newId = nextId;
    nextId++; /* reserve this ID forever, even if the task is later deleted */

    tasks[taskCount].id = newId;
    strncpy(tasks[taskCount].description, description, DESCRIPTION_LEN - 1);
    tasks[taskCount].description[DESCRIPTION_LEN - 1] = '\0'; /* guarantee termination */
    tasks[taskCount].isComplete = 0;

    taskCount++;

    printf("Added task %d: %s\n", newId, description);
}

/* Section 9.3: listTasks() now takes a filter so the same function can
 * show all tasks, only incomplete ones, or only completed ones. This is
 * exactly the "simple if check inside the loop" suggested in the book. */
static void listTasks(ListFilter filter) {
    if (taskCount == 0) {
        printf("No tasks yet. Add one from the menu!\n");
        return;
    }

    int shownAny = 0;

    printf("\n%-4s %-10s %s\n", "ID", "Status", "Description");
    printf("--------------------------------------------\n");

    for (int i = 0; i < taskCount; i++) {
        if (filter == FILTER_INCOMPLETE && tasks[i].isComplete) {
            continue; /* skip completed tasks when filtering for incomplete */
        }
        if (filter == FILTER_COMPLETE && !tasks[i].isComplete) {
            continue; /* skip incomplete tasks when filtering for completed */
        }

        printf("%-4d %-10s %s\n",
               tasks[i].id,
               tasks[i].isComplete ? "[Done]" : "[ ]",
               tasks[i].description);
        shownAny = 1;
    }

    if (!shownAny) {
        printf("(no tasks match this filter)\n");
    }

    printf("\n");
}

static void completeTask(int id) {
    for (int i = 0; i < taskCount; i++) {
        if (tasks[i].id == id) {
            tasks[i].isComplete = 1;
            printf("Task %d marked as complete.\n", id);
            return;
        }
    }
    printf("No task found with ID %d.\n", id);
}

/* Section 9.2: edit an existing task's description in place. This follows
 * the same "search by ID" pattern as completeTask(), but overwrites the
 * description field with strcpy/strncpy instead of flipping isComplete. */
static void editTask(int id, const char *newDescription) {
    for (int i = 0; i < taskCount; i++) {
        if (tasks[i].id == id) {
            strncpy(tasks[i].description, newDescription, DESCRIPTION_LEN - 1);
            tasks[i].description[DESCRIPTION_LEN - 1] = '\0';
            printf("Task %d updated.\n", id);
            return;
        }
    }
    printf("No task found with ID %d.\n", id);
}

static void deleteTask(int id) {
    int indexToDelete = -1;

    for (int i = 0; i < taskCount; i++) {
        if (tasks[i].id == id) {
            indexToDelete = i;
            break;
        }
    }

    if (indexToDelete == -1) {
        printf("No task found with ID %d.\n", id);
        return;
    }

    /* Shift every task after the deleted one back by one slot. Note that
     * we deliberately do NOT reuse the deleted task's ID for anything
     * else -- that is exactly the confusing behaviour section 9.4 fixes. */
    for (int i = indexToDelete; i < taskCount - 1; i++) {
        tasks[i] = tasks[i + 1];
    }

    taskCount--;
    printf("Task %d deleted.\n", id);
}

/* =========================================================================
 * SECTION 9.3: Sorting
 * ========================================================================= */

/* A classic bubble sort: repeatedly walk the array, swapping any pair of
 * neighbouring tasks that are out of order, until a full pass makes no
 * swaps. It's not the fastest sorting algorithm, but for a to-do list
 * with at most a few hundred items its simplicity makes it a good
 * teaching example. Sorts alphabetically by description (case-sensitive,
 * using strcmp's natural ordering). */
static void sortTasksByDescription(void) {
    for (int i = 0; i < taskCount - 1; i++) {
        int swappedThisPass = 0;

        for (int j = 0; j < taskCount - 1 - i; j++) {
            if (strcmp(tasks[j].description, tasks[j + 1].description) > 0) {
                /* strcmp returns > 0 when the first string sorts AFTER
                 * the second one alphabetically, so we swap them. */
                Task temp = tasks[j];       /* whole-struct copy, see below */
                tasks[j] = tasks[j + 1];
                tasks[j + 1] = temp;
                swappedThisPass = 1;
            }
        }

        /* If nothing was swapped on this pass, the array is already
         * fully sorted and we can stop early instead of doing the
         * remaining (wasted) passes. */
        if (!swappedThisPass) {
            break;
        }
    }

    printf("Tasks sorted alphabetically by description.\n");
}

/* Moves completed tasks to the bottom of the list while leaving the
 * relative order of tasks within each group (incomplete / complete)
 * unchanged. This uses the same bubble-sort mechanism, but compares
 * isComplete instead of description -- a incomplete task (0) should
 * never come after a completed task (1). */
static void sortTasksByCompletionStatus(void) {
    for (int i = 0; i < taskCount - 1; i++) {
        int swappedThisPass = 0;

        for (int j = 0; j < taskCount - 1 - i; j++) {
            if (tasks[j].isComplete > tasks[j + 1].isComplete) {
                Task temp = tasks[j];
                tasks[j] = tasks[j + 1];
                tasks[j + 1] = temp;
                swappedThisPass = 1;
            }
        }

        if (!swappedThisPass) {
            break;
        }
    }

    printf("Completed tasks moved to the bottom of the list.\n");
}

/* =========================================================================
 * Menu / interactive mode
 * ========================================================================= */

static void showMenu(void) {
    printf("\n===== To-Do List Manager =====\n");
    printf("1. Add a task\n");
    printf("2. List tasks (all / incomplete / completed)\n");
    printf("3. Mark a task as complete\n");
    printf("4. Edit a task's description\n");
    printf("5. Sort tasks (by description / by completion)\n");
    printf("6. Delete a task\n");
    printf("7. Save and exit\n");
    printf("Choose an option: ");
}

static void runInteractiveMode(void) {
    printf("Loaded %d task(s) from %s.\n", taskCount, FILENAME);

    int running = 1;

    while (running) {
        showMenu();

        /* Section 9.1: every place the original program read a raw
         * integer with a bare scanf("%d", ...) has been replaced with
         * readValidatedInt(), which re-prompts automatically on bad
         * input instead of leaving the program confused. */
        int choice = readValidatedInt("");

        switch (choice) {
            case 1: {
                char description[DESCRIPTION_LEN];
                readValidatedLine("Enter task description: ", description, sizeof(description));
                addTask(description);
                break;
            }

            case 2: {
                printf("  1) All tasks\n  2) Incomplete only\n  3) Completed only\n");
                int sub = readValidatedInt("Choose a view: ");
                if (sub == 2) {
                    listTasks(FILTER_INCOMPLETE);
                } else if (sub == 3) {
                    listTasks(FILTER_COMPLETE);
                } else {
                    listTasks(FILTER_ALL);
                }
                break;
            }

            case 3: {
                int id = readValidatedInt("Enter task ID to mark complete: ");
                completeTask(id);
                break;
            }

            case 4: {
                int id = readValidatedInt("Enter task ID to edit: ");
                char newDescription[DESCRIPTION_LEN];
                readValidatedLine("Enter new description: ", newDescription, sizeof(newDescription));
                editTask(id, newDescription);
                break;
            }

            case 5: {
                printf("  1) Alphabetically by description\n  2) Completed tasks to the bottom\n");
                int sub = readValidatedInt("Choose a sort: ");
                if (sub == 1) {
                    sortTasksByDescription();
                } else if (sub == 2) {
                    sortTasksByCompletionStatus();
                } else {
                    printf("Invalid option.\n");
                }
                break;
            }

            case 6: {
                int id = readValidatedInt("Enter task ID to delete: ");
                deleteTask(id);
                break;
            }

            case 7:
                saveTasks();
                printf("Tasks saved. Goodbye!\n");
                running = 0;
                break;

            default:
                printf("Invalid option. Please choose 1-7.\n");
        }
    }
}

/* =========================================================================
 * SECTION 9.7: Command-line arguments
 * ========================================================================= */

static void printUsage(const char *programName) {
    printf("Usage:\n");
    printf("  %s                          Launch the interactive menu\n", programName);
    printf("  %s add \"description\"        Add a new task\n", programName);
    printf("  %s list [all|done|pending]  List tasks (default: all)\n", programName);
    printf("  %s complete <id>            Mark a task complete\n", programName);
    printf("  %s edit <id> \"description\"  Change a task's description\n", programName);
    printf("  %s delete <id>              Delete a task\n", programName);
    printf("\nExample:\n");
    printf("  ./todo add \"Buy milk\"\n");
}

/* Handles the case where the program is invoked with extra words after
 * its own name, e.g.:
 *
 *     ./todo add "Buy milk"
 *
 * argc ("argument count") tells us how many words are on the command
 * line, including the program's own name. argv ("argument vector") is
 * an array of those words as strings -- argv[0] is the program name,
 * argv[1] is the first real argument ("add" in the example above), and
 * so on. argv[argc] is guaranteed to be NULL, marking the end.
 *
 * Returns 1 if a command was recognised and handled (meaning the caller
 * should save and exit immediately), or 0 if there was no recognised
 * command (meaning the caller should fall back to the interactive menu).
 */
static int runCommandLineMode(int argc, char *argv[]) {
    if (argc < 2) {
        return 0; /* no extra arguments -- use the interactive menu */
    }

    const char *command = argv[1];

    if (strcmp(command, "add") == 0) {
        if (argc < 3) {
            printf("Error: 'add' requires a description in quotes.\n");
            printUsage(argv[0]);
            return 1;
        }
        addTask(argv[2]);
        saveTasks();
        return 1;
    }

    if (strcmp(command, "list") == 0) {
        ListFilter filter = FILTER_ALL;
        if (argc >= 3) {
            if (strcmp(argv[2], "done") == 0) {
                filter = FILTER_COMPLETE;
            } else if (strcmp(argv[2], "pending") == 0) {
                filter = FILTER_INCOMPLETE;
            }
            /* Anything else (including "all") falls through to FILTER_ALL. */
        }
        listTasks(filter);
        return 1;
    }

    if (strcmp(command, "complete") == 0) {
        if (argc < 3) {
            printf("Error: 'complete' requires a task ID.\n");
            printUsage(argv[0]);
            return 1;
        }
        completeTask(atoi(argv[2]));
        saveTasks();
        return 1;
    }

    if (strcmp(command, "edit") == 0) {
        if (argc < 4) {
            printf("Error: 'edit' requires a task ID and a new description.\n");
            printUsage(argv[0]);
            return 1;
        }
        editTask(atoi(argv[2]), argv[3]);
        saveTasks();
        return 1;
    }

    if (strcmp(command, "delete") == 0) {
        if (argc < 3) {
            printf("Error: 'delete' requires a task ID.\n");
            printUsage(argv[0]);
            return 1;
        }
        deleteTask(atoi(argv[2]));
        saveTasks();
        return 1;
    }

    if (strcmp(command, "help") == 0 || strcmp(command, "--help") == 0) {
        printUsage(argv[0]);
        return 1;
    }

    printf("Unrecognized command: %s\n\n", command);
    printUsage(argv[0]);
    return 1; /* still "handled" -- we don't want to fall into the menu */
}

/* =========================================================================
 * main
 * ========================================================================= */

int main(int argc, char *argv[]) {
    initTasks();  /* section 9.6: allocate the initial dynamic array      */
    loadTasks();  /* sections 9.4/9.5: binary load, including nextId      */

    /* Section 9.7: if the user supplied extra words on the command line,
     * handle them directly and exit without ever showing the menu.
     * Otherwise, fall back to the familiar interactive experience. */
    if (runCommandLineMode(argc, argv)) {
        freeTasks();
        return 0;
    }

    runInteractiveMode();

    freeTasks(); /* section 9.6: always release what we malloc/realloc'd */
    return 0;
}

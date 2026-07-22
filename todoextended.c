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

#include <stdio.h>    // printf, scanf, fopen/fclose, fread/fwrite, fprintf, snprintf.
#include <string.h>   // strcpy, strncpy, strcmp -- string comparison and copying helpers.
#include <stdlib.h>   /* malloc, realloc, free, atoi */
#include <ctype.h>    /* isspace, used by the input-validation helpers */

/* -------------------------------------------------------------------------
 * Constants
 * ---------------------------------------------------------------------- */

/* There is no more MAX_TASKS! (see section 9.6). Instead we start with a
 * small capacity and grow the array with realloc() as needed. This constant
 * is only the *initial* capacity and the amount we grow by each time we
 * run out of room -- it is a starting point, not a hard ceiling. */
#define INITIAL_CAPACITY 4   // How many Task slots we allocate before any tasks are ever added.

/* Section 9.5: we now save to a binary file instead of a text file. Binary
 * files are conventionally given a different extension so nobody tries to
 * open them in a text editor by mistake. */
#define FILENAME "tasks.bin"   // Path (relative to the working directory) of the save file.

/* Maximum length of a task description, unchanged from earlier chapters. */
#define DESCRIPTION_LEN 100   // Size, in bytes, of the description buffer inside each Task.

/* -------------------------------------------------------------------------
 * The Task struct (unchanged from Chapter 3/6 -- still just three fields)
 * ---------------------------------------------------------------------- */
typedef struct {
    int  id;                          // Unique, ever-increasing identifier for this task.
    char description[DESCRIPTION_LEN]; // Null-terminated text of the task, up to 99 visible chars.
    int  isComplete;                  // 0 = not done, 1 = done.
} Task;                               // Names the struct type "Task" for use everywhere below.

/* -------------------------------------------------------------------------
 * Global storage (Section 9.6: now a pointer + capacity, not a fixed array)
 * ---------------------------------------------------------------------- */
static Task *tasks = NULL;      /* pointer to a heap-allocated array of Task */
static int   taskCount = 0;     /* how many tasks are currently in use      */
static int   taskCapacity = 0;  /* how many tasks we currently have room for */

/* Section 9.4: nextId only ever increases. It is no longer derived from
 * taskCount (which would let IDs be reused after a delete), and it is
 * saved to and loaded from disk right alongside the tasks themselves. */
static int nextId = 1;   // The id that will be assigned to the *next* task created.

/* Filter values used by listTasks() -- see section 9.3. */
typedef enum {
    FILTER_ALL,          // Show every task regardless of completion state.
    FILTER_INCOMPLETE,   // Show only tasks whose isComplete flag is 0.
    FILTER_COMPLETE      // Show only tasks whose isComplete flag is 1.
} ListFilter;            // Names the enum type "ListFilter" for use in function signatures.

/* -------------------------------------------------------------------------
 * Function prototypes
 * ---------------------------------------------------------------------- */

/* Dynamic memory management (9.6) */
static void initTasks(void);        // Allocates the first block of heap memory for `tasks`.
static void ensureCapacity(void);   // Grows `tasks` with realloc() when it's full.
static void freeTasks(void);        // Releases the heap memory used by `tasks`.

/* Persistence (9.5, 9.4 -- nextId is now part of the saved file) */
static void loadTasks(void);   // Reads nextId, taskCount, and all Task records from FILENAME.
static void saveTasks(void);   // Writes nextId, taskCount, and all Task records to FILENAME.

/* Core task operations (Chapters 6-7, extended in 9.2/9.4) */
static void addTask(const char *description);                       // Appends a new task.
static void listTasks(ListFilter filter);                           // Prints tasks matching filter.
static void completeTask(int id);                                   // Marks a task done by id.
static void editTask(int id, const char *newDescription);   /* 9.2 */ // Replaces a task's description.
static void deleteTask(int id);                                     // Removes a task by id.

/* Sorting (9.3) */
static void sortTasksByDescription(void);       // Bubble-sorts tasks alphabetically.
static void sortTasksByCompletionStatus(void);  // Bubble-sorts incomplete tasks before complete ones.

/* Input validation helpers (9.1) */
static int  readValidatedInt(const char *prompt);                                   // Loops until a valid int is typed.
static void readValidatedLine(const char *prompt, char *buffer, size_t bufferSize); // Loops until a non-empty line is typed.

/* Menu / interactive mode */
static void showMenu(void);            // Prints the numbered interactive menu.
static void runInteractiveMode(void);  // Runs the classic prompt-and-read menu loop.

/* Command-line mode (9.7) */
static int  runCommandLineMode(int argc, char *argv[]);   // Handles "todo add ..." style invocations.
static void printUsage(const char *programName);          // Prints command-line usage/help text.

/* =========================================================================
 * SECTION 9.6: Dynamic memory management
 * ========================================================================= */

/* Allocates the initial block of memory for the tasks array. Called once,
 * right at the start of main(), before loadTasks() needs anywhere to put
 * the tasks it reads from disk. */
static void initTasks(void) {
    taskCapacity = INITIAL_CAPACITY;               // Start small; ensureCapacity() will grow this later.
    tasks = malloc(sizeof(Task) * taskCapacity);    // Ask the heap for room for `taskCapacity` Task structs.

    if (tasks == NULL) {
        /* malloc() returns NULL if the allocation fails (e.g. the system
         * is out of memory). There is nothing sensible we can do without
         * anywhere to store tasks, so we print an error and exit. */
        fprintf(stderr, "Fatal error: could not allocate memory for tasks.\n"); // Report to stderr, not stdout.
        exit(1);                                    // Terminate immediately with a non-zero (failure) status.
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

    int newCapacity = taskCapacity * 2;                              // Double the current capacity.
    Task *newBlock = realloc(tasks, sizeof(Task) * newCapacity);     // Ask the heap to resize the block in place if possible.

    if (newBlock == NULL) {
        /* IMPORTANT: if realloc() fails, it returns NULL but leaves the
         * ORIGINAL block untouched. We must not overwrite `tasks` with
         * NULL here, or we would leak the original memory and crash the
         * next time we tried to use it. We simply report the failure and
         * keep running with the existing (still full) array. */
        fprintf(stderr, "Warning: could not grow task storage. "
                         "Task list is full for now.\n");   // Non-fatal warning -- the program keeps running.
        return;                                              // Leave `tasks`/`taskCapacity` exactly as they were.
    }

    tasks = newBlock;            // Point `tasks` at the (possibly moved) newly-resized block.
    taskCapacity = newCapacity;  // Record that we now have room for `newCapacity` tasks.
}

/* Releases the heap memory used by the tasks array. Called once, right
 * before the program exits, so tools like valgrind report a clean run
 * with no memory leaks. */
static void freeTasks(void) {
    free(tasks);        // Return the heap memory to the system.
    tasks = NULL;        // Avoid leaving a dangling pointer that could be accidentally reused.
    taskCount = 0;        // Reset bookkeeping to match the now-empty state.
    taskCapacity = 0;      // Reset bookkeeping to match the now-empty state.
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
    FILE *file = fopen(FILENAME, "wb");        // Open (or create/truncate) the binary save file for writing.
    if (file == NULL) {
        printf("Error: could not open %s for writing.\n", FILENAME);  // Report the failure to the user.
        return;                                                        // Nothing more we can do.
    }

    fwrite(&nextId, sizeof(int), 1, file);      // Write the nextId counter first, as the file header.
    fwrite(&taskCount, sizeof(int), 1, file);   // Write how many Task records follow, right after nextId.

    /* One fwrite() call writes the whole array of structs at once --
     * much faster than looping and writing one field at a time, because
     * struct layout in memory is already contiguous. */
    fwrite(tasks, sizeof(Task), taskCount, file);  // Dump all `taskCount` Task structs in one shot.

    fclose(file);   // Flush buffered writes to disk and release the file handle.
}

static void loadTasks(void) {
    /* "rb" = read, binary mode -- see the note above about why binary
     * mode matters here, especially on Windows. */
    FILE *file = fopen(FILENAME, "rb");   // Try to open the binary save file for reading.
    if (file == NULL) {
        /* No save file yet -- perfectly normal on first run. Start fresh
         * with an empty list and IDs beginning at 1. */
        taskCount = 0;   // No tasks to load.
        nextId = 1;       // IDs start over from the beginning.
        return;            // Nothing more to do -- `tasks` is already allocated by initTasks().
    }

    int savedCount = 0;   // Will hold how many Task records the file says it contains.

    /* Read the header fields first. We check the return value of fread()
     * (it reports how many *items* were fully read) so a truncated or
     * corrupt file doesn't leave nextId/savedCount holding garbage. */
    if (fread(&nextId, sizeof(int), 1, file) != 1 ||        // Read nextId; fread() should report 1 item read.
        fread(&savedCount, sizeof(int), 1, file) != 1) {    // Read savedCount; also expect exactly 1 item read.
        printf("Warning: %s appears to be corrupted. Starting empty.\n", FILENAME); // Header didn't parse cleanly.
        fclose(file);       // Close the (unusable) file handle.
        taskCount = 0;        // Fall back to an empty list...
        nextId = 1;             // ...with IDs restarting from 1.
        return;                  // Give up on loading this file.
    }

    /* Make sure our dynamic array actually has room for everything the
     * file claims to contain before we try to read it in. taskCount is
     * temporarily set equal to taskCapacity so ensureCapacity() (which
     * only grows once taskCount has caught up to taskCapacity) is willing
     * to keep doubling the array on each pass through this loop. */
    while (taskCapacity < savedCount) {              // Keep growing until we have room for savedCount tasks.
        int capacityBeforeGrow = taskCapacity;        // Remember capacity before attempting to grow.
        taskCount = taskCapacity; /* trick ensureCapacity() into growing */  // Fool ensureCapacity() into thinking we're full.
        ensureCapacity();                              // Attempt to double the capacity.

        /* Safety valve: if ensureCapacity() could not grow (out of
         * memory), capacity will be unchanged from before the call --
         * stop here rather than loop forever or read past the array. */
        if (taskCapacity == capacityBeforeGrow) {      // realloc() must have failed inside ensureCapacity().
            break;                                       // Stop trying to grow further.
        }
    }
    taskCount = 0; /* restore -- the real count is set below from fread() */  // Undo the temporary trick above.

    int actuallyToRead = savedCount;         // How many Task records we'll actually attempt to read.
    if (actuallyToRead > taskCapacity) {     // If we couldn't grow enough to fit everything the file claims...
        actuallyToRead = taskCapacity;        // ...only read as many as we actually have room for.
    }

    taskCount = (int)fread(tasks, sizeof(Task), (size_t)actuallyToRead, file); // Bulk-read the Task records; fread() returns how many were fully read.

    fclose(file);   // Done reading -- release the file handle.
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
    int c;                                        // Holds each character read; must be int (not char) to detect EOF.
    while ((c = getchar()) != '\n' && c != EOF) {  // Keep reading characters until we hit a newline or end-of-input.
        /* discard */                              // We don't do anything with `c` -- just consuming it is the point.
    }
}

/* Repeatedly prompts until the user types a valid integer, then returns
 * it. This directly implements the section 9.1 exercise: check the
 * return value of scanf (it tells you how many values were successfully
 * read) and re-prompt if it doesn't match what you expected. */
static int readValidatedInt(const char *prompt) {
    int value;        // Will hold the successfully parsed integer once we get one.
    int scanResult;   // Holds scanf()'s return value: number of items matched, or EOF.

    while (1) {                          // Loop forever until we return a valid value or exit() on EOF.
        printf("%s", prompt);            // Show the caller-supplied prompt text (may be empty).

        /* scanf("%d", ...) returns the number of successfully matched
         * items -- here that should be exactly 1. If the user typed
         * non-numeric text, scanf() leaves `value` untouched and returns
         * 0 (or EOF if input ended entirely). */
        scanResult = scanf("%d", &value);   // Attempt to read one integer from standard input.

        if (scanResult == 1) {              // Exactly one integer was successfully parsed.
            clearInputLine(); /* discard any trailing junk on the line */  // Remove leftover text/newline before the next read.
            return value;                    // Hand the valid integer back to the caller.
        }

        if (scanResult == EOF) {
            /* Input stream closed (e.g. Ctrl+D). There's nothing more we
             * can read, so exit cleanly rather than loop forever. */
            printf("\nInput ended unexpectedly. Exiting.\n");  // Explain why the program is stopping.
            freeTasks();                                        // Clean up heap memory before exiting.
            exit(1);                                             // Terminate with a non-zero (failure) status.
        }

        /* scanResult was 0: the input didn't look like a number at all.
         * Clear the bad text out of the buffer and ask again. */
        printf("That doesn't look like a number. Please try again.\n"); // Tell the user their input was rejected.
        clearInputLine();                                                 // Discard the bad input so it isn't re-parsed.
    }
}

/* Repeatedly prompts until the user types a non-empty line of text (up to
 * bufferSize - 1 characters), then copies it into `buffer`. Used for task
 * descriptions, where an empty entry is almost certainly a mistake. */
static void readValidatedLine(const char *prompt, char *buffer, size_t bufferSize) {
    while (1) {                       // Loop until valid input is captured or we exit() on EOF.
        printf("%s", prompt);         // Display the prompt text passed in by the caller.

        /* The leading space in the format string tells scanf() to skip
         * any leftover whitespace (such as the newline left behind by a
         * previous %d read) before it starts matching %99[^\n]. The width
         * (bufferSize - 1) leaves room for the terminating '\0'. */
        char format[32];                                            // Small buffer to build the scanf() format string in.
        snprintf(format, sizeof(format), " %%%zu[^\n]", bufferSize - 1); // Build something like " %99[^\n]" dynamically from bufferSize.

        int scanResult = scanf(format, buffer);   // Attempt to read a line of text into `buffer` using the built format.

        if (scanResult == EOF) {
            printf("\nInput ended unexpectedly. Exiting.\n");  // Input stream closed unexpectedly.
            freeTasks();                                        // Free heap memory before shutting down.
            exit(1);                                             // Exit with a failure status code.
        }

        if (scanResult == 1 && buffer[0] != '\0') {   // A non-empty string was successfully captured.
            clearInputLine();                            // Discard anything left over on the line (e.g. extra text).
            return;                                       // We're done -- `buffer` now holds the valid line.
        }

        printf("Description cannot be empty. Please try again.\n"); // Either nothing matched, or it was an empty line.
        clearInputLine();                                             // Clear the bad/empty input before retrying.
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
    ensureCapacity(); /* section 9.6: grow the array first if it's full */  // Make sure there's room before writing.

    int newId = nextId;   // Capture the id that will be assigned to this new task.
    nextId++; /* reserve this ID forever, even if the task is later deleted */  // Advance the counter so IDs never repeat.

    tasks[taskCount].id = newId;                                                  // Store the new id in the next free slot.
    strncpy(tasks[taskCount].description, description, DESCRIPTION_LEN - 1);      // Copy at most DESCRIPTION_LEN-1 bytes safely.
    tasks[taskCount].description[DESCRIPTION_LEN - 1] = '\0'; /* guarantee termination */ // strncpy() may not null-terminate on truncation, so force it.
    tasks[taskCount].isComplete = 0;                                               // New tasks always start incomplete.

    taskCount++;   // The array now holds one more task.

    printf("Added task %d: %s\n", newId, description);   // Confirm to the user what was added and with which id.
}

/* Section 9.3: listTasks() now takes a filter so the same function can
 * show all tasks, only incomplete ones, or only completed ones. This is
 * exactly the "simple if check inside the loop" suggested in the book. */
static void listTasks(ListFilter filter) {
    if (taskCount == 0) {                                          // Nothing at all has been added yet.
        printf("No tasks yet. Add one from the menu!\n");
        return;                                                     // Nothing further to print.
    }

    int shownAny = 0;   // Tracks whether the filter matched at least one task, for a friendlier empty-result message.

    printf("\n%-4s %-10s %s\n", "ID", "Status", "Description");   // Column headers, left-aligned.
    printf("--------------------------------------------\n");     // Divider line under the headers.

    for (int i = 0; i < taskCount; i++) {                          // Walk through every task in storage order.
        if (filter == FILTER_INCOMPLETE && tasks[i].isComplete) {
            continue; /* skip completed tasks when filtering for incomplete */  // Not relevant to this view -- move on.
        }
        if (filter == FILTER_COMPLETE && !tasks[i].isComplete) {
            continue; /* skip incomplete tasks when filtering for completed */  // Not relevant to this view -- move on.
        }

        printf("%-4d %-10s %s\n",                                  // Print id, status, and description in aligned columns.
               tasks[i].id,                                          // The task's numeric id.
               tasks[i].isComplete ? "[Done]" : "[ ]",                // Human-readable completion marker.
               tasks[i].description);                                 // The task text itself.
        shownAny = 1;                                                // Remember that at least one row was printed.
    }

    if (!shownAny) {                                                // The loop above never printed anything.
        printf("(no tasks match this filter)\n");
    }

    printf("\n");   // Trailing blank line for readability.
}

static void completeTask(int id) {
    for (int i = 0; i < taskCount; i++) {    // Search for a task whose id matches.
        if (tasks[i].id == id) {              // Found it.
            tasks[i].isComplete = 1;            // Flip the completion flag on.
            printf("Task %d marked as complete.\n", id);  // Confirm success to the user.
            return;                              // No need to keep searching.
        }
    }
    printf("No task found with ID %d.\n", id);   // Reached the end of the array without a match.
}

/* Section 9.2: edit an existing task's description in place. This follows
 * the same "search by ID" pattern as completeTask(), but overwrites the
 * description field with strcpy/strncpy instead of flipping isComplete. */
static void editTask(int id, const char *newDescription) {
    for (int i = 0; i < taskCount; i++) {                                    // Search for the task with a matching id.
        if (tasks[i].id == id) {                                              // Found the task to edit.
            strncpy(tasks[i].description, newDescription, DESCRIPTION_LEN - 1); // Copy the new text in safely, bounded by size.
            tasks[i].description[DESCRIPTION_LEN - 1] = '\0';                  // Force null-termination in case of truncation.
            printf("Task %d updated.\n", id);                                  // Confirm the update to the user.
            return;                                                             // Done -- no need to keep searching.
        }
    }
    printf("No task found with ID %d.\n", id);   // No task in the array had that id.
}

static void deleteTask(int id) {
    int indexToDelete = -1;   // -1 means "not found yet"; will become the array index of the match, if any.

    for (int i = 0; i < taskCount; i++) {   // Search through the array for a matching id.
        if (tasks[i].id == id) {             // Found the task to remove.
            indexToDelete = i;                 // Remember where it is.
            break;                              // Stop searching -- ids are unique, so one match is enough.
        }
    }

    if (indexToDelete == -1) {                    // The search above never found a match.
        printf("No task found with ID %d.\n", id); // Tell the user the id doesn't exist.
        return;                                     // Nothing to delete.
    }

    /* Shift every task after the deleted one back by one slot. Note that
     * we deliberately do NOT reuse the deleted task's ID for anything
     * else -- that is exactly the confusing behaviour section 9.4 fixes. */
    for (int i = indexToDelete; i < taskCount - 1; i++) {   // Starting at the gap left by the deleted task...
        tasks[i] = tasks[i + 1];                              // ...pull each following task one slot to the left.
    }

    taskCount--;                                  // The array now holds one fewer task.
    printf("Task %d deleted.\n", id);             // Confirm the deletion to the user.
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
    for (int i = 0; i < taskCount - 1; i++) {          // Outer pass counter -- each pass "bubbles" one more item into place.
        int swappedThisPass = 0;                        // Tracks whether any swap happened during this pass.

        for (int j = 0; j < taskCount - 1 - i; j++) {   // Inner loop compares each adjacent pair not yet finalized.
            if (strcmp(tasks[j].description, tasks[j + 1].description) > 0) {
                /* strcmp returns > 0 when the first string sorts AFTER
                 * the second one alphabetically, so we swap them. */
                Task temp = tasks[j];       /* whole-struct copy, see below */  // Save tasks[j] before it gets overwritten.
                tasks[j] = tasks[j + 1];                                          // Move the later-sorting task earlier.
                tasks[j + 1] = temp;                                              // Put the saved task into the later slot.
                swappedThisPass = 1;                                              // Record that a swap occurred.
            }
        }

        /* If nothing was swapped on this pass, the array is already
         * fully sorted and we can stop early instead of doing the
         * remaining (wasted) passes. */
        if (!swappedThisPass) {   // The array is fully sorted -- no point in further passes.
            break;                  // Exit the outer loop early.
        }
    }

    printf("Tasks sorted alphabetically by description.\n");   // Confirm completion to the user.
}

/* Moves completed tasks to the bottom of the list while leaving the
 * relative order of tasks within each group (incomplete / complete)
 * unchanged. This uses the same bubble-sort mechanism, but compares
 * isComplete instead of description -- a incomplete task (0) should
 * never come after a completed task (1). */
static void sortTasksByCompletionStatus(void) {
    for (int i = 0; i < taskCount - 1; i++) {          // Outer pass counter, same bubble-sort structure as above.
        int swappedThisPass = 0;                        // Tracks whether this pass made any changes.

        for (int j = 0; j < taskCount - 1 - i; j++) {   // Compare each adjacent pair of tasks.
            if (tasks[j].isComplete > tasks[j + 1].isComplete) {   // A completed task (1) sits before an incomplete one (0).
                Task temp = tasks[j];          // Save the out-of-order task.
                tasks[j] = tasks[j + 1];         // Move the incomplete task earlier.
                tasks[j + 1] = temp;              // Move the completed task later.
                swappedThisPass = 1;               // Record that a swap happened.
            }
        }

        if (!swappedThisPass) {   // No swaps means the array is already correctly ordered.
            break;                  // Stop early -- further passes would do nothing.
        }
    }

    printf("Completed tasks moved to the bottom of the list.\n");   // Confirm completion to the user.
}

/* =========================================================================
 * Menu / interactive mode
 * ========================================================================= */

static void showMenu(void) {
    printf("\n===== To-Do List Manager =====\n");             // Banner/title for the menu.
    printf("1. Add a task\n");                                 // Option 1: create a task.
    printf("2. List tasks (all / incomplete / completed)\n");  // Option 2: view tasks, with a sub-menu for filtering.
    printf("3. Mark a task as complete\n");                    // Option 3: complete a task by id.
    printf("4. Edit a task's description\n");                  // Option 4: change a task's text by id.
    printf("5. Sort tasks (by description / by completion)\n");// Option 5: reorder the list, with a sub-menu for sort type.
    printf("6. Delete a task\n");                               // Option 6: remove a task by id.
    printf("7. Save and exit\n");                               // Option 7: persist to disk and quit.
    printf("Choose an option: ");                               // Prompt for the user's numeric choice.
}

static void runInteractiveMode(void) {
    printf("Loaded %d task(s) from %s.\n", taskCount, FILENAME);   // Report how many tasks were restored from disk.

    int running = 1;   // Loop control flag: 1 = keep looping, 0 = exit the menu loop.

    while (running) {         // Repeats until the user chooses "Save and exit".
        showMenu();             // Print the numbered menu.

        /* Section 9.1: every place the original program read a raw
         * integer with a bare scanf("%d", ...) has been replaced with
         * readValidatedInt(), which re-prompts automatically on bad
         * input instead of leaving the program confused. */
        int choice = readValidatedInt("");   // Read the user's menu selection, re-prompting on bad input.

        switch (choice) {                     // Branch based on the chosen menu option.
            case 1: {                          // "Add a task".
                char description[DESCRIPTION_LEN];                                    // Buffer to hold the typed description.
                readValidatedLine("Enter task description: ", description, sizeof(description)); // Read a non-empty line safely.
                addTask(description);                                                  // Create the new task.
                break;                                                                  // Back to the menu.
            }

            case 2: {                          // "List tasks", with a filter sub-menu.
                printf("  1) All tasks\n  2) Incomplete only\n  3) Completed only\n"); // Sub-menu options.
                int sub = readValidatedInt("Choose a view: ");    // Read which filter to apply.
                if (sub == 2) {
                    listTasks(FILTER_INCOMPLETE);   // Show only incomplete tasks.
                } else if (sub == 3) {
                    listTasks(FILTER_COMPLETE);     // Show only completed tasks.
                } else {
                    listTasks(FILTER_ALL);          // Any other choice (including 1) shows everything.
                }
                break;                              // Back to the menu.
            }

            case 3: {                          // "Mark a task as complete".
                int id = readValidatedInt("Enter task ID to mark complete: ");   // Read which task to complete.
                completeTask(id);                                                 // Perform the update.
                break;                                                            // Back to the menu.
            }

            case 4: {                          // "Edit a task's description".
                int id = readValidatedInt("Enter task ID to edit: ");        // Read which task to edit.
                char newDescription[DESCRIPTION_LEN];                          // Buffer for the replacement text.
                readValidatedLine("Enter new description: ", newDescription, sizeof(newDescription)); // Read the new text.
                editTask(id, newDescription);                                    // Apply the edit.
                break;                                                           // Back to the menu.
            }

            case 5: {                          // "Sort tasks", with a sort-type sub-menu.
                printf("  1) Alphabetically by description\n  2) Completed tasks to the bottom\n"); // Sub-menu options.
                int sub = readValidatedInt("Choose a sort: ");   // Read which sort to run.
                if (sub == 1) {
                    sortTasksByDescription();          // Alphabetical sort.
                } else if (sub == 2) {
                    sortTasksByCompletionStatus();      // Completion-status sort.
                } else {
                    printf("Invalid option.\n");         // Anything else is not a recognized sort type.
                }
                break;                                    // Back to the menu.
            }

            case 6: {                          // "Delete a task".
                int id = readValidatedInt("Enter task ID to delete: ");   // Read which task to remove.
                deleteTask(id);                                            // Perform the deletion.
                break;                                                     // Back to the menu.
            }

            case 7:                            // "Save and exit".
                saveTasks();                       // Persist all tasks (and nextId) to disk.
                printf("Tasks saved. Goodbye!\n"); // Friendly farewell message.
                running = 0;                        // Clear the loop flag so the while loop ends.
                break;                               // Formally end this case (loop is about to exit anyway).

            default:                           // Anything outside 1-7.
                printf("Invalid option. Please choose 1-7.\n");   // Ask the user to try again.
        }
    }
}

/* =========================================================================
 * SECTION 9.7: Command-line arguments
 * ========================================================================= */

static void printUsage(const char *programName) {
    printf("Usage:\n");                                                              // Header line for the usage text.
    printf("  %s                          Launch the interactive menu\n", programName); // No arguments -> menu mode.
    printf("  %s add \"description\"        Add a new task\n", programName);          // "add" command usage.
    printf("  %s list [all|done|pending]  List tasks (default: all)\n", programName); // "list" command usage.
    printf("  %s complete <id>            Mark a task complete\n", programName);      // "complete" command usage.
    printf("  %s edit <id> \"description\"  Change a task's description\n", programName); // "edit" command usage.
    printf("  %s delete <id>              Delete a task\n", programName);             // "delete" command usage.
    printf("\nExample:\n");                                                            // Example section header.
    printf("  ./todo add \"Buy milk\"\n");                                             // A concrete example invocation.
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

    const char *command = argv[1];   // The first word after the program name, e.g. "add", "list", etc.

    if (strcmp(command, "add") == 0) {          // The user ran "todo add ...".
        if (argc < 3) {                           // No description was supplied after "add".
            printf("Error: 'add' requires a description in quotes.\n");
            printUsage(argv[0]);                    // Remind the user how the command should be used.
            return 1;                                // Handled (with an error) -- don't fall through to the menu.
        }
        addTask(argv[2]);      // Create the task using the supplied description.
        saveTasks();            // Persist immediately since there's no interactive "save and exit" step.
        return 1;                // Command was handled.
    }

    if (strcmp(command, "list") == 0) {         // The user ran "todo list ...".
        ListFilter filter = FILTER_ALL;           // Default to showing everything unless told otherwise.
        if (argc >= 3) {                           // An optional filter word was supplied.
            if (strcmp(argv[2], "done") == 0) {
                filter = FILTER_COMPLETE;             // "done" -> only completed tasks.
            } else if (strcmp(argv[2], "pending") == 0) {
                filter = FILTER_INCOMPLETE;            // "pending" -> only incomplete tasks.
            }
            /* Anything else (including "all") falls through to FILTER_ALL. */
        }
        listTasks(filter);    // Print the tasks matching the chosen filter.
        return 1;               // Command was handled.
    }

    if (strcmp(command, "complete") == 0) {     // The user ran "todo complete <id>".
        if (argc < 3) {                           // No id was supplied.
            printf("Error: 'complete' requires a task ID.\n");
            printUsage(argv[0]);                    // Show usage help.
            return 1;                                // Handled (with an error).
        }
        completeTask(atoi(argv[2]));   // Convert the id text to an int and mark that task complete.
        saveTasks();                     // Persist the change immediately.
        return 1;                         // Command was handled.
    }

    if (strcmp(command, "edit") == 0) {         // The user ran "todo edit <id> "text"".
        if (argc < 4) {                           // Missing either the id or the new description (or both).
            printf("Error: 'edit' requires a task ID and a new description.\n");
            printUsage(argv[0]);                    // Show usage help.
            return 1;                                // Handled (with an error).
        }
        editTask(atoi(argv[2]), argv[3]);   // Convert the id text to an int and apply the new description.
        saveTasks();                          // Persist the change immediately.
        return 1;                              // Command was handled.
    }

    if (strcmp(command, "delete") == 0) {       // The user ran "todo delete <id>".
        if (argc < 3) {                           // No id was supplied.
            printf("Error: 'delete' requires a task ID.\n");
            printUsage(argv[0]);                    // Show usage help.
            return 1;                                // Handled (with an error).
        }
        deleteTask(atoi(argv[2]));   // Convert the id text to an int and remove that task.
        saveTasks();                   // Persist the change immediately.
        return 1;                       // Command was handled.
    }

    if (strcmp(command, "help") == 0 || strcmp(command, "--help") == 0) {   // The user explicitly asked for help.
        printUsage(argv[0]);      // Show the usage text.
        return 1;                   // Handled -- don't launch the interactive menu.
    }

    printf("Unrecognized command: %s\n\n", command);   // The first argument didn't match any known command.
    printUsage(argv[0]);                                 // Show usage help as a hint.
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
    if (runCommandLineMode(argc, argv)) {   // Returns 1 if a recognized command was run and handled.
        freeTasks();                          // Clean up heap memory before this early exit.
        return 0;                              // Signal successful completion to the OS.
    }

    runInteractiveMode();   // No command-line arguments were given -- fall back to the interactive menu.

    freeTasks(); /* section 9.6: always release what we malloc/realloc'd */   // Clean up heap memory.
    return 0;                                                                   // Signal successful completion to the OS.
}

#include <stdio.h>                  // Gives us printf, scanf, fopen, fclose, fprintf, fscanf, etc.
#include <string.h>                 // Gives us strcpy for copying C-strings.
#include <stdlib.h>                 // Standard library (not heavily used here, but conventional to include).

#define MAX_TASKS 100               // Hard ceiling on how many tasks the array can ever hold.
#define FILENAME "tasks.txt"        // Name of the text file we load from / save to on disk.

// A Task bundles together everything we need to know about one to-do item.
typedef struct {
    int id;                         // Unique number identifying this task (assigned when added).
    char description[100];          // The text of the task, up to 99 characters plus a null terminator.
    int isComplete;                 // 0 = not done yet, 1 = marked complete.
} Task;                             // The new type name we can now use instead of "struct <anonymous>".

Task tasks[MAX_TASKS];              // Fixed-size array holding every task currently in memory.
int taskCount = 0;                  // How many of the slots in `tasks` are actually in use right now.

// Forward declarations (prototypes) so functions can be defined in any order
// below and still be called from main() or from each other without warnings.
void loadTasks(void);               // Reads saved tasks from FILENAME into the `tasks` array.
void saveTasks(void);               // Writes the current `tasks` array out to FILENAME.
void addTask(const char *description); // Creates a new task with the given description.
void listTasks(void);               // Prints every task currently in memory to the screen.
void completeTask(int id);          // Marks the task with the given id as complete.
void deleteTask(int id);            // Removes the task with the given id from the array.
void showMenu(void);                // Prints the numbered list of options the user can choose from.

// Loads previously saved tasks from disk into the in-memory `tasks` array.
void loadTasks(void) {
    FILE *file = fopen(FILENAME, "r");     // Try to open the save file for reading in text mode.
    if (file == NULL) {                    // fopen() returns NULL if the file doesn't exist yet.
        return;                            // Nothing to load on a first run -- just leave taskCount as 0.
    }
    taskCount = 0;                         // Start counting tasks from scratch as we read them in.
    while (taskCount < MAX_TASKS &&        // Keep going as long as there's room left in the array...
           fscanf(file, "%d|%d|%99[^\n]\n",        // ...and each line matches "id|isComplete|description".
                  &tasks[taskCount].id,             // Read the numeric id into the current slot.
                  &tasks[taskCount].isComplete,      // Read the 0/1 completion flag into the current slot.
                  tasks[taskCount].description) == 3) { // %99[^\n] reads up to 99 non-newline chars; expect 3 matches total.
        taskCount++;                        // A task was successfully parsed, so count it and move to the next slot.
    }
    fclose(file);                           // Always close the file handle once we're done reading.
}

// Writes every task currently in memory back out to the save file, overwriting it.
void saveTasks(void) {
    FILE *file = fopen(FILENAME, "w");      // Open (or create) the save file for writing in text mode.
    if (file == NULL) {                     // This can fail if, e.g., the disk is full or read-only.
        printf("Error: could not open %s for writing.\n", FILENAME); // Tell the user something went wrong.
        return;                             // Bail out early since there's no file to write to.
    }
    for (int i = 0; i < taskCount; i++) {   // Walk through every task currently held in memory.
        fprintf(file, "%d|%d|%s\n",         // Write it out in the same "id|isComplete|description" format loadTasks() expects.
                tasks[i].id, tasks[i].isComplete, tasks[i].description);
    }
    fclose(file);                           // Flush and close the file so the data is actually saved to disk.
}

// Adds a brand-new task with the given description to the end of the list.
void addTask(const char *description) {
    if (taskCount >= MAX_TASKS) {           // Check whether the fixed-size array is already full.
        printf("Task list is full. Cannot add more tasks.\n"); // Warn the user instead of writing out of bounds.
        return;                             // Stop here -- there's no room to add anything.
    }
    int newId = taskCount + 1;              // Simple id scheme: one more than the current number of tasks.
    tasks[taskCount].id = newId;            // Store the new id in the next free slot.
    strcpy(tasks[taskCount].description, description); // Copy the caller's description into the task's buffer.
    tasks[taskCount].isComplete = 0;        // Brand-new tasks always start out incomplete.
    taskCount++;                            // The array now has one more task in use.
    printf("Added task %d: %s\n", newId, description); // Confirm to the user what was just added.
}

// Prints a formatted table of every task currently in memory.
void listTasks(void) {
    if (taskCount == 0) {                   // Special-case an empty list so we don't print a header with nothing under it.
        printf("No tasks yet. Add one from the menu!\n");
        return;                             // Nothing more to do.
    }
    printf("\n%-4s %-10s %s\n", "ID", "Status", "Description"); // Column headers, left-aligned and padded.
    printf("----------------------------------------\n");      // A simple visual divider line.
    for (int i = 0; i < taskCount; i++) {   // Loop over every task in the array in order.
        printf("%-4d %-10s %s\n",           // Print id, status, and description in aligned columns.
               tasks[i].id,                          // The task's numeric id.
               tasks[i].isComplete ? "[Done]" : "[ ]", // Human-readable status based on the isComplete flag.
               tasks[i].description);                 // The task's description text.
    }
    printf("\n");                            // Trailing blank line for readability before the next menu prompt.
}

// Finds the task with the given id and marks it as complete.
void completeTask(int id) {
    for (int i = 0; i < taskCount; i++) {   // Search through every task looking for a matching id.
        if (tasks[i].id == id) {            // Found the task we're looking for.
            tasks[i].isComplete = 1;        // Flip its completion flag on.
            printf("Task %d marked as complete.\n", id); // Let the user know it worked.
            return;                         // No need to keep searching once we've found and updated it.
        }
    }
    printf("No task found with ID %d.\n", id); // We looped through everything and never found a match.
}

// Finds the task with the given id and removes it from the array, shifting later tasks down.
void deleteTask(int id) {
    int indexToDelete = -1;                 // -1 means "not found yet"; will hold the array index if we find it.
    for (int i = 0; i < taskCount; i++) {   // Search through every task looking for a matching id.
        if (tasks[i].id == id) {            // Found the task to delete.
            indexToDelete = i;              // Remember its position in the array.
            break;                          // Stop searching -- we only need the first (and only) match.
        }
    }
    if (indexToDelete == -1) {              // The loop above never set indexToDelete, so nothing matched.
        printf("No task found with ID %d.\n", id); // Tell the user the id wasn't found.
        return;                             // Nothing to delete, so stop here.
    }
    for (int i = indexToDelete; i < taskCount - 1; i++) { // Starting at the deleted slot, shift every later task...
        tasks[i] = tasks[i + 1];            // ...one position to the left, overwriting the deleted entry.
    }
    taskCount--;                            // The array now holds one fewer task.
    printf("Task %d deleted.\n", id);       // Confirm the deletion to the user.
}

// Prints the main menu of options for the user to choose from.
void showMenu(void) {
    printf("\n===== To-Do List Manager =====\n"); // Title banner for the menu.
    printf("1. Add a task\n");              // Option 1: create a new task.
    printf("2. List all tasks\n");          // Option 2: display every task.
    printf("3. Mark a task as complete\n"); // Option 3: flip a task's isComplete flag on.
    printf("4. Delete a task\n");           // Option 4: remove a task entirely.
    printf("5. Save and exit\n");           // Option 5: persist tasks to disk and quit the program.
    printf("Choose an option: \n");         // Prompt telling the user to type their choice next.
}

// Program entry point: loads saved tasks, then loops showing the menu until the user exits.
int main(void) {
    loadTasks();                            // Populate `tasks`/`taskCount` from disk, if a save file exists.
    printf("Loaded %d task(s) from %s.\n", taskCount, FILENAME); // Tell the user how many tasks were restored.

    int choice = 0;                         // Will hold whatever menu number the user types each loop iteration.
    int running = 1;                        // Loop control flag: 1 means keep looping, 0 means exit the while loop.

    while (running) {                       // Main program loop -- repeats until the user picks "Save and exit".
        showMenu();                         // Display the numbered list of options.
        scanf("%d", &choice);               // Read the user's menu selection as an integer.

        switch (choice) {                   // Branch based on which menu option was chosen.
            case 1: {                       // "Add a task" was selected.
                char description[100];      // Local buffer to hold the description the user types.
                printf("Enter task description: ");     // Prompt for the description text.
                scanf(" %99[^\n]", description);         // Read up to 99 chars up to (not including) a newline; leading space skips leftover whitespace.
                addTask(description);       // Hand the description off to addTask() to store it.
                break;                       // Done handling this menu option; go back to the top of the loop.
            }
            case 2:                         // "List all tasks" was selected.
                listTasks();                 // Print every task currently in memory.
                break;                       // Return to the menu.
            case 3: {                       // "Mark a task as complete" was selected.
                int id;                      // Will hold the task id the user wants to complete.
                printf("Enter task ID to mark complete: "); // Prompt for the id.
                scanf("%d", &id);            // Read the id as an integer.
                completeTask(id);            // Ask completeTask() to find and update that task.
                break;                       // Return to the menu.
            }
            case 4: {                       // "Delete a task" was selected.
                int id;                      // Will hold the task id the user wants to delete.
                printf("Enter task ID to delete: ");     // Prompt for the id.
                scanf("%d", &id);            // Read the id as an integer.
                deleteTask(id);              // Ask deleteTask() to find and remove that task.
                break;                       // Return to the menu.
            }
            case 5:                         // "Save and exit" was selected.
                saveTasks();                 // Write the current in-memory tasks back out to disk.
                printf("Tasks saved. Goodbye!\n"); // Friendly farewell message.
                running = 0;                 // Clear the loop flag so the while loop ends after this iteration.
                break;                       // Not strictly needed since the loop is about to end, but kept for consistency.
            default:                        // The user typed something that isn't 1-5.
                printf("Invalid option. Please choose 1-5.\n"); // Ask them to try again; the loop will re-show the menu.
        }
    }

    return 0;                                // Signal to the operating system that the program finished successfully.
}

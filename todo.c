#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#define MAX_TASKS 100
#define FILENAME "tasks.txt"

typedef struct {
    int id;
    char description[100];
    int isComplete;
} Task;

Task tasks[MAX_TASKS];
int taskCount = 0;

void loadTasks(void);
void saveTasks(void);
void addTask(const char *description);
void listTasks(void);
void completeTask(int id);
void deleteTask(int id);
void showMenu(void);

void loadTasks(void) {
    FILE *file = fopen(FILENAME, "r");
    if (file == NULL) {
        return;
    }
    taskCount = 0;
    while (taskCount < MAX_TASKS &&
           fscanf(file, "%d|%d|%99[^\n]\n",
                  &tasks[taskCount].id,
                  &tasks[taskCount].isComplete,
                  tasks[taskCount].description) == 3) {
        taskCount++;
    }
    fclose(file);
}

void saveTasks(void) {
    FILE *file = fopen(FILENAME, "w");
    if (file == NULL) {
        printf("Error: could not open %s for writing.\n", FILENAME);
        return;
    }
    for (int i = 0; i < taskCount; i++) {
        fprintf(file, "%d|%d|%s\n",
                tasks[i].id, tasks[i].isComplete, tasks[i].description);
    }
    fclose(file);
}

void addTask(const char *description) {
    if (taskCount >= MAX_TASKS) {
        printf("Task list is full. Cannot add more tasks.\n");
        return;
    }
    int newId = taskCount + 1;
    tasks[taskCount].id = newId;
    strcpy(tasks[taskCount].description, description);
    tasks[taskCount].isComplete = 0;
    taskCount++;
    printf("Added task %d: %s\n", newId, description);
}

void listTasks(void) {
    if (taskCount == 0) {
        printf("No tasks yet. Add one from the menu!\n");
        return;
    }
    printf("\n%-4s %-10s %s\n", "ID", "Status", "Description");
    printf("----------------------------------------\n");
    for (int i = 0; i < taskCount; i++) {
        printf("%-4d %-10s %s\n",
               tasks[i].id,
               tasks[i].isComplete ? "[Done]" : "[ ]",
               tasks[i].description);
    }
    printf("\n");
}

void completeTask(int id) {
    for (int i = 0; i < taskCount; i++) {
        if (tasks[i].id == id) {
            tasks[i].isComplete = 1;
            printf("Task %d marked as complete.\n", id);
            return;
        }
    }
    printf("No task found with ID %d.\n", id);
}

void deleteTask(int id) {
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
    for (int i = indexToDelete; i < taskCount - 1; i++) {
        tasks[i] = tasks[i + 1];
    }
    taskCount--;
    printf("Task %d deleted.\n", id);
}

void showMenu(void) {
    printf("\n===== To-Do List Manager =====\n");
    printf("1. Add a task\n");
    printf("2. List all tasks\n");
    printf("3. Mark a task as complete\n");
    printf("4. Delete a task\n");
    printf("5. Save and exit\n");
    printf("Choose an option: \n");
}

int main(void) {
    loadTasks();
    printf("Loaded %d task(s) from %s.\n", taskCount, FILENAME);

    int choice = 0;
    int running = 1;

    while (running) {
        showMenu();
        scanf("%d", &choice);

        switch (choice) {
            case 1: {
                char description[100];
                printf("Enter task description: ");
                scanf(" %99[^\n]", description);
                addTask(description);
                break;
            }
            case 2:
                listTasks();
                break;
            case 3: {
                int id;
                printf("Enter task ID to mark complete: ");
                scanf("%d", &id);
                completeTask(id);
                break;
            }
            case 4: {
                int id;
                printf("Enter task ID to delete: ");
                scanf("%d", &id);
                deleteTask(id);
                break;
            }
            case 5:
                saveTasks();
                printf("Tasks saved. Goodbye!\n");
                running = 0;
                break;
            default:
                printf("Invalid option. Please choose 1-5.\n");
        }
    }

    return 0;
}

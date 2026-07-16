# TodoInC

A command-line to-do list manager written in C.

This project is the accompanying source code for the textbook **"Learning C by Building a Command-Line To-Do List Manager: A Hands-On Introduction to C Programming Through File I/O, Structs, and CRUD Logic"** by Benjamin Fadina.

The textbook walks through building this program from scratch, chapter by chapter, covering:

- Structs, to model a to-do item as a record with several fields
- Arrays, to hold a list of to-do items in memory
- File I/O, to save and load the list from disk (`tasks.txt`)
- Functions, to organize the program into clear, reusable pieces
- CRUD logic (Create, Read, Update, Delete), the pattern behind most real-world software

The code in this repository (`todo.c`) reflects the complete, final version of the program as assembled in Appendix A of the book.

## What It Does

Running the program presents a simple text menu:

1. Add a new task
2. List all tasks, showing which are complete and which are pending
3. Mark a task as complete
4. Delete a task
5. Save and exit

Tasks are stored in a fixed-size array while the program runs, and saved to a plain-text file (`tasks.txt`) so they persist between runs.

## Building and Running

You'll need a C compiler such as GCC (via MinGW-w64/MSYS2 on Windows, Xcode Command Line Tools on macOS, or your distro's package manager on Linux).

```bash
gcc todo.c -o todo
```

Then run it:

```bash
./todo        # macOS / Linux
todo.exe      # Windows (Command Prompt or PowerShell)
```

## License

This project is licensed under the MIT License — see [LICENSE](LICENSE) for details.

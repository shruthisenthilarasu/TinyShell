# TinyShell

A lightweight Unix shell implementation in C demonstrating core operating systems concepts including process management, inter-process communication, and system-level programming.

## Project Overview

TinyShell is a command-line interpreter that provides a subset of standard Unix shell functionality. The implementation focuses on robust process lifecycle management, proper file descriptor handling, and memory safety. The shell supports command execution, I/O redirection, and pipelines while maintaining clean separation between parsing, execution, and resource management.

## Features Implemented

- **Command Execution**: Execute system binaries and local executables via PATH resolution
- **Process Management**: Full child process lifecycle handling with proper wait semantics
- **I/O Redirection**: Input (`<`) and output (`>`) redirection with file descriptor management
- **Pipelines**: Single pipeline support (`command1 | command2`) with inter-process communication
- **Built-in Commands**: `cd` for directory navigation and `exit` for shell termination
- **Zombie Prevention**: Automatic cleanup of terminated child processes via signal handlers
- **Error Handling**: Comprehensive error checking with meaningful error messages
- **Memory Safety**: Defensive programming practices ensuring no memory leaks or invalid accesses

## System Calls Used

| System Call | Purpose |
|------------|---------|
| `fork()` | Create child processes for command execution |
| `execvp()` | Execute commands with automatic PATH resolution |
| `waitpid()` | Wait for child processes and capture exit status |
| `pipe()` | Create inter-process communication channels |
| `open()` | Open files for I/O redirection |
| `dup2()` | Redirect standard input/output streams |
| `close()` | Properly close file descriptors to prevent leaks |
| `signal()` | Register handlers for process lifecycle events |
| `chdir()` | Change current working directory |

## Compilation and Execution

### Build

```bash
make
```

This compiles the shell with debugging symbols (`-g`) and strict warnings (`-Wall -Wextra`).

### Run

```bash
./shell
```

The shell displays a `tinyshell>` prompt and accepts commands until `exit` is entered or EOF (Ctrl+D) is received.

### Clean

```bash
make clean
```

Removes compiled binaries.

## Example Usage

### Basic Commands
```bash
tinyshell> ls -la
tinyshell> pwd
tinyshell> cat file.txt
```

### Input Redirection
```bash
tinyshell> cat < input.txt
tinyshell> wc -l < data.txt
```

### Output Redirection
```bash
tinyshell> ls > file_list.txt
tinyshell> echo "Hello, World!" > greeting.txt
```

### Pipelines
```bash
tinyshell> ls | grep .c
tinyshell> cat file.txt | wc -l
tinyshell> ps aux | grep shell
```

### Combined Operations
```bash
tinyshell> cat < input.txt | grep pattern > output.txt
```

### Built-in Commands
```bash
tinyshell> cd /usr/bin
tinyshell> cd              # Changes to home directory
tinyshell> exit
```

## Debugging Tools

### Valgrind Memory Analysis

```bash
make valgrind
```

Runs the shell under Valgrind with full leak checking:
- `--leak-check=full`: Detects all memory leaks
- `--show-leak-kinds=all`: Shows all leak types
- `--track-origins=yes`: Tracks origin of uninitialized values

**Result**: Clean run with no memory leaks or invalid reads/writes.

### GDB Debugging

```bash
make debug
```

Launches GDB for interactive debugging. Common commands:

```gdb
(gdb) break main              # Set breakpoint at main
(gdb) break execute_command   # Set breakpoint at command execution
(gdb) run                     # Start execution
(gdb) continue                # Continue execution
(gdb) print argv              # Inspect variables
(gdb) backtrace               # View call stack
```

## Technical Highlights

- **Process Lifecycle**: Proper use of `WIFEXITED`, `WEXITSTATUS`, `WIFSIGNALED` macros for status interpretation
- **File Descriptor Management**: All FDs properly closed to prevent leaks and deadlocks
- **Memory Management**: Dynamic allocation with comprehensive cleanup on all code paths
- **Error Recovery**: Shell continues operation after command failures, preventing cascading errors
- **Signal Handling**: SIGCHLD handler prevents zombie process accumulation

## Code Quality

- Compiled with `-Wall -Wextra` for maximum warning detection
- Memory-safe: All allocations paired with corresponding frees
- Defensive programming: NULL checks and bounds validation throughout
- Well-documented: Comments explain memory ownership and file descriptor flow
- Valgrind-clean: No memory leaks, no invalid reads/writes

## Project Structure

```
TinyShell/
├── shell.c          # Main shell implementation
├── Makefile         # Build configuration
└── README.md        # This file
```

## Skills Demonstrated

- **System Programming**: Direct use of Unix system calls for process and I/O management
- **Memory Management**: Careful tracking and cleanup of dynamically allocated memory
- **Concurrency**: Proper handling of multiple child processes and inter-process communication
- **Error Handling**: Robust error checking and recovery mechanisms
- **Debugging**: Proficiency with Valgrind and GDB for memory and runtime debugging

---

*This project demonstrates proficiency in low-level systems programming and serves as a foundation for understanding operating system internals.*

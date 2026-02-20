# Mini-Shell Implementation

The **Mini-shell** is a custom command-line interpreter designed to mimic the core functionalities of the Bash shell. It provides a text-based interface to interact with the operating system, supporting internal commands, environment variable management, and complex execution logic.

## Core Features

### 1. Process Management & Execution

The shell manages the execution of external applications by handling child processes and resource synchronization.
* **Execution Model**: It utilizes the `fork-exec` model to run commands in separate child processes.
* **Program Loading**: The shell employs `execvp()` to load executables and search through the system's `PATH`.
* **Synchronization**: Foreground tasks are synchronized using `waitpid()`, ensuring the parent process waits for completion before prompting for new input.

### 2. Built-in Commands
Commands that modify the shell's internal state are implemented as built-ins to avoid unnecessary process creation.
* **Navigation**: The `cd` command is implemented using the `chdir()` system call.
* **Termination**: Support for `exit` and `quit` allows for a graceful shutdown of the interpreter.
* **Environment Management**: Users can assign variables (e.g., `VAR=value`) and expand them (e.g., `$VAR`) through `setenv()` and `getenv()`.

### 3. Operators and Control Flow

Mini-shell supports advanced command chaining with specific priorities:
* **Sequential (`;`)**: Runs commands one after another in a linear sequence.
* **Parallel (`&`)**: Executes multiple commands simultaneously by creating concurrent child processes.
* **Pipes (`|`)**: Connects the standard output of one process to the standard input of another using anonymous pipes (`pipe()`).
* **Conditional (`&&`, `||`)**: Implements logical execution paths where command success or failure determines subsequent actions.

### 4. Advanced I/O Redirection
The shell allows for flexible manipulation of file descriptors to redirect standard streams.
* **Standard Redirection**: Supports `<` (input), `>` (output truncation), and `2>` (error truncation).
* **Append Mode**: Implements `>>` and `2>>` for adding data to existing files without overwriting.
* **Combined Streams**: Supports `&>` for redirecting both `stdout` and `stderr` to a single destination.
* **System Implementation**: Redirections are achieved through `open()` with specific flags and the `dup2()` system call.

## Technical Details

### Architecture
* **Parser**: A Lex/Yacc-based parser transforms raw input strings into an abstract command tree (`command_t`).
* **Memory Management**: The shell includes robust cleanup routines to deallocate command arguments and buffers, preventing memory leaks.

## Usage

### Build
Compile the project using the provided `Makefile`:
```bash
make
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <sys/types.h>
#include <fcntl.h>
#include <errno.h>
#include <signal.h>

#define MAX_LINE 1024
#define MAX_ARGS 64
#define MAX_PIPES 16

// Global variables
pid_t background_pids[100];
int background_count = 0;

// Function prototypes
char** parse_input(char* line);
void free_argv(char** argv);
char** parse_command(char* line, int* argc);
char* resolve_path(char* command);
char* parse_input_redirection(char** argv);
char* parse_output_redirection(char** argv);
void execute_command(char** argv);
void execute_single_pipeline(char** argv1, char** argv2);
void execute_pipeline(char** commands, int num_commands, int is_background);
void cleanup_zombies(void);
void handle_sigchld(int sig);
int parse_redirection(char** args, int argc, char** input_file, char** output_file, int* is_background);

int main(void) {
    char line[MAX_LINE];
    
    // Set up signal handler for zombie process cleanup
    signal(SIGCHLD, handle_sigchld);
    
    while (1) {
        // Clean up any zombie processes
        cleanup_zombies();
        
        // Print prompt
        printf("tinyshell> ");
        fflush(stdout);
        
        // Read input
        if (fgets(line, MAX_LINE, stdin) == NULL) {
            if (feof(stdin)) {
                printf("\n");
                break; // EOF (Ctrl+D)
            }
            continue;
        }
        
        // Remove newline
        line[strcspn(line, "\n")] = 0;
        
        // Skip empty lines
        if (strlen(line) == 0) {
            continue;
        }
        
        // Check for exit command
        if (strcmp(line, "exit") == 0) {
            break;
        }
        
        // Check for pipeline operator
        char* pipe_pos = strchr(line, '|');
        if (pipe_pos != NULL) {
            // Split line at pipe position
            *pipe_pos = '\0';
            char* cmd1_str = line;
            char* cmd2_str = pipe_pos + 1;
            
            // Trim whitespace from both commands
            while (*cmd1_str == ' ' || *cmd1_str == '\t') cmd1_str++;
            while (*cmd2_str == ' ' || *cmd2_str == '\t') cmd2_str++;
            
            // Remove trailing whitespace from cmd1
            // Memory safety: cmd1_str points into line buffer, safe to modify
            size_t cmd1_len = strlen(cmd1_str);
            if (cmd1_len > 0) {
                char* end = cmd1_str + cmd1_len - 1;
                while (end > cmd1_str && (*end == ' ' || *end == '\t')) {
                    *end = '\0';
                    end--;
                }
            }
            
            // Validate: both commands must be non-empty
            // Memory safety: strlen is safe on null-terminated strings
            if (cmd1_str[0] == '\0' || cmd2_str[0] == '\0') {
                fprintf(stderr, "Error: Invalid pipeline syntax\n");
                continue;
            }
            
            // Parse both commands
            // Memory ownership: parse_input allocates memory, must free with free_argv
            char** argv1 = parse_input(cmd1_str);
            char** argv2 = parse_input(cmd2_str);
            
            // Validate: both commands must parse successfully
            // Memory cleanup: Free allocated memory on error to prevent leaks
            if (argv1 == NULL || (argv1[0] == NULL)) {
                fprintf(stderr, "Error: Invalid command before pipe\n");
                if (argv1 != NULL) free_argv(argv1);
                if (argv2 != NULL) free_argv(argv2);
                continue;
            }
            if (argv2 == NULL || (argv2[0] == NULL)) {
                fprintf(stderr, "Error: Invalid command after pipe\n");
                if (argv1 != NULL) free_argv(argv1);
                if (argv2 != NULL) free_argv(argv2);
                continue;
            }
            
            execute_single_pipeline(argv1, argv2);
            
            // Memory cleanup: Always free allocated memory after execution
            free_argv(argv1);
            free_argv(argv2);
        } else {
            // No pipeline, execute single command
            // Memory ownership: parse_input allocates memory, must free with free_argv
            char** argv = parse_input(line);
            if (argv != NULL) {
                execute_command(argv);
                // Memory cleanup: Always free allocated memory after execution
                free_argv(argv);
            }
        }
    }
    
    // Clean up any remaining background processes
    cleanup_zombies();
    
    return 0;
}

// Parse input line into tokens (argv-style array)
// Returns NULL-terminated array of dynamically allocated strings
// Returns NULL if input is empty or only whitespace
// Memory ownership: Caller must free the returned array and all strings using free_argv()
// All memory is dynamically allocated and must be freed by caller
char** parse_input(char* line) {
    if (line == NULL) {
        return NULL;
    }
    
    // Skip leading whitespace (safe: line is null-terminated)
    while (*line == ' ' || *line == '\t' || *line == '\n' || *line == '\r') {
        line++;
    }
    
    // Check if line is empty after trimming
    if (*line == '\0') {
        return NULL;
    }
    
    // Count tokens first to allocate appropriate size
    // Memory: strdup allocates, must free before return
    char* line_copy = strdup(line);
    if (line_copy == NULL) {
        return NULL;  // Out of memory
    }
    
    int token_count = 0;
    char* token;
    char* saveptr;
    
    token = strtok_r(line_copy, " \t\n\r", &saveptr);
    while (token != NULL) {
        token_count++;
        token = strtok_r(NULL, " \t\n\r", &saveptr);
    }
    
    free(line_copy);  // Free temporary copy
    
    if (token_count == 0) {
        return NULL;
    }
    
    // Allocate array for tokens (token_count + 1 for NULL terminator)
    // Memory: malloc allocates array of pointers, must free on error
    char** argv = malloc((token_count + 1) * sizeof(char*));
    if (argv == NULL) {
        return NULL;  // Out of memory
    }
    
    // Initialize array to NULL for safety
    for (int j = 0; j <= token_count; j++) {
        argv[j] = NULL;
    }
    
    // Tokenize again and allocate memory for each token
    // Memory: strdup allocates each token, must free all on error
    line_copy = strdup(line);
    if (line_copy == NULL) {
        free(argv);  // Free array on error
        return NULL;
    }
    
    int i = 0;
    token = strtok_r(line_copy, " \t\n\r", &saveptr);
    while (token != NULL && i < token_count) {
        argv[i] = strdup(token);
        if (argv[i] == NULL) {
            // Memory cleanup: Free already allocated tokens on error
            // This prevents memory leaks if allocation fails mid-way
            for (int j = 0; j < i; j++) {
                free(argv[j]);
                argv[j] = NULL;
            }
            free(argv);
            free(line_copy);
            return NULL;
        }
        i++;
        token = strtok_r(NULL, " \t\n\r", &saveptr);
    }
    
    argv[i] = NULL; // NULL-terminate the array
    free(line_copy);  // Free temporary copy
    
    return argv;  // Caller owns this memory and must free with free_argv()
}

// Free argv array allocated by parse_input
// Memory ownership: This function takes ownership of argv and frees all memory
// Safe to call with NULL or partially allocated arrays
void free_argv(char** argv) {
    if (argv == NULL) {
        return;
    }
    
    // Free all string pointers in the array
    // Stop at NULL terminator (end of array)
    for (int i = 0; argv[i] != NULL; i++) {
        free(argv[i]);  // Free each dynamically allocated string
        argv[i] = NULL; // Prevent double-free (defensive)
    }
    free(argv);  // Free the array itself
}

// Parse input redirection from argv array
// Returns filename if found, NULL otherwise
// Modifies argv to remove "<" and filename tokens
// Memory ownership: Does NOT allocate memory, only modifies argv array
// Defensive: Validates filename exists and is non-empty
char* parse_input_redirection(char** argv) {
    if (argv == NULL) {
        return NULL;
    }
    
    char* input_file = NULL;
    int i, j;
    
    // Find "<" operator and extract filename
    // Memory safety: argv is NULL-terminated, safe to iterate
    for (i = 0; argv[i] != NULL; i++) {
        if (strcmp(argv[i], "<") == 0) {
            // Defensive check: filename must exist after "<"
            if (argv[i + 1] == NULL || argv[i + 1][0] == '\0') {
                // Invalid syntax: "<" without filename
                // Return NULL to indicate error (caller should handle)
                return NULL;
            }
            input_file = argv[i + 1];  // Return pointer to filename (no allocation)
            // Remove "<" and filename from argv
            // Shift remaining arguments left by 2 positions
            // Memory safety: argv is NULL-terminated, safe to shift
            for (j = i; argv[j + 2] != NULL; j++) {
                argv[j] = argv[j + 2];
            }
            argv[j] = NULL;  // Ensure NULL termination
            break;
        }
    }
    
    return input_file;  // Returns pointer, caller does NOT own this memory
}

// Parse output redirection from argv array
// Returns filename if found, NULL otherwise
// Modifies argv to remove ">" and filename tokens
// Memory ownership: Does NOT allocate memory, only modifies argv array
// Defensive: Validates filename exists and is non-empty
char* parse_output_redirection(char** argv) {
    if (argv == NULL) {
        return NULL;
    }
    
    char* output_file = NULL;
    int i, j;
    
    // Find ">" operator and extract filename
    // Memory safety: argv is NULL-terminated, safe to iterate
    for (i = 0; argv[i] != NULL; i++) {
        if (strcmp(argv[i], ">") == 0) {
            // Defensive check: filename must exist after ">"
            if (argv[i + 1] == NULL || argv[i + 1][0] == '\0') {
                // Invalid syntax: ">" without filename
                // Return NULL to indicate error (caller should handle)
                return NULL;
            }
            output_file = argv[i + 1];  // Return pointer to filename (no allocation)
            // Remove ">" and filename from argv
            // Shift remaining arguments left by 2 positions
            // Memory safety: argv is NULL-terminated, safe to shift
            for (j = i; argv[j + 2] != NULL; j++) {
                argv[j] = argv[j + 2];
            }
            argv[j] = NULL;  // Ensure NULL termination
            break;
        }
    }
    
    return output_file;  // Returns pointer, caller does NOT own this memory
}

// Parse a single command into arguments
char** parse_command(char* line, int* argc) {
    char** args = malloc(MAX_ARGS * sizeof(char*));
    *argc = 0;
    char* token;
    char* saveptr;
    
    token = strtok_r(line, " \t", &saveptr);
    while (token != NULL && *argc < MAX_ARGS - 1) {
        args[(*argc)++] = token;
        token = strtok_r(NULL, " \t", &saveptr);
    }
    args[*argc] = NULL;
    
    return args;
}

// Resolve command path using PATH environment variable
char* resolve_path(char* command) {
    // If command contains '/', treat as absolute or relative path
    if (strchr(command, '/') != NULL) {
        if (access(command, F_OK) == 0) {
            return strdup(command);
        }
        return NULL;
    }
    
    // Get PATH environment variable
    char* path_env = getenv("PATH");
    if (path_env == NULL) {
        return NULL;
    }
    
    // Copy PATH to avoid modifying environment
    char* path_copy = strdup(path_env);
    char* path_token;
    char* saveptr;
    
    path_token = strtok_r(path_copy, ":", &saveptr);
    while (path_token != NULL) {
        char full_path[1024];
        snprintf(full_path, sizeof(full_path), "%s/%s", path_token, command);
        
        if (access(full_path, F_OK) == 0) {
            free(path_copy);
            return strdup(full_path);
        }
        
        path_token = strtok_r(NULL, ":", &saveptr);
    }
    
    free(path_copy);
    return NULL;
}

// Parse redirection operators and background process indicator
int parse_redirection(char** args, int argc, char** input_file, char** output_file, int* is_background) {
    *input_file = NULL;
    *output_file = NULL;
    *is_background = 0;
    
    int new_argc = 0;
    
    for (int i = 0; i < argc; i++) {
        if (strcmp(args[i], "<") == 0) {
            if (i + 1 < argc) {
                *input_file = args[i + 1];
                i++; // Skip the filename
            }
        } else if (strcmp(args[i], ">") == 0) {
            if (i + 1 < argc) {
                *output_file = args[i + 1];
                i++; // Skip the filename
            }
        } else if (strcmp(args[i], "&") == 0) {
            *is_background = 1;
        } else {
            args[new_argc++] = args[i];
        }
    }
    
    args[new_argc] = NULL;
    return new_argc;
}

// Execute a single command
void execute_command(char** argv) {
    if (argv == NULL || argv[0] == NULL) {
        return;
    }
    
    // Handle built-in commands (execute in current process)
    if (strcmp(argv[0], "cd") == 0) {
        if (argv[1] != NULL) {
            if (chdir(argv[1]) != 0) {
                perror("cd");
            }
        } else {
            chdir(getenv("HOME"));
        }
        return;
    }
    
    // Fork process
    pid_t pid = fork();
    
    if (pid < 0) {
        perror("fork");
        return;
    }
    
    if (pid == 0) {
        // Child process
        // FD flow: stdin(0), stdout(1), stderr(2) are inherited from parent
        // We redirect these as needed, then execvp replaces process image
        
        // Parse and handle input redirection
        // FD flow: Open file -> dup2 to stdin(0) -> close original FD
        char* input_file = parse_input_redirection(argv);
        if (input_file != NULL) {
            // Defensive: parse_input_redirection already validates, but double-check
            if (strlen(input_file) == 0) {
                fprintf(stderr, "Error: Missing input filename\n");
                exit(1);
            }
            
            // Open input file (read-only)
            int fd = open(input_file, O_RDONLY);
            if (fd < 0) {
                perror("open input file");
                exit(1);
            }
            
            // Redirect stdin to input file
            // After dup2, both fd and STDIN_FILENO point to the file
            if (dup2(fd, STDIN_FILENO) < 0) {
                perror("dup2");
                close(fd);  // Close on error to prevent leak
                exit(1);
            }
            
            // Close original FD (stdin now has its own reference)
            // This prevents FD leak - we only need stdin pointing to file
            close(fd);
        }
        
        // Parse and handle output redirection
        // FD flow: Create/open file -> dup2 to stdout(1) -> close original FD
        char* output_file = parse_output_redirection(argv);
        if (output_file != NULL) {
            // Defensive: parse_output_redirection already validates, but double-check
            if (strlen(output_file) == 0) {
                fprintf(stderr, "Error: Missing output filename\n");
                exit(1);
            }
            
            // Create/truncate output file with read/write permissions for owner
            int fd = open(output_file, O_CREAT | O_WRONLY | O_TRUNC, 0644);
            if (fd < 0) {
                perror("open output file");
                exit(1);
            }
            
            // Redirect stdout to output file
            // After dup2, both fd and STDOUT_FILENO point to the file
            if (dup2(fd, STDOUT_FILENO) < 0) {
                perror("dup2");
                close(fd);  // Close on error to prevent leak
                exit(1);
            }
            
            // Close original FD (stdout now has its own reference)
            // This prevents FD leak - we only need stdout pointing to file
            close(fd);
        }
        
        // Validate: command must exist after redirection parsing
        if (argv[0] == NULL) {
            fprintf(stderr, "Error: Empty command after parsing redirection\n");
            exit(1);
        }
        
        // Execute command using execvp
        // execvp() automatically resolves PATH for commands without '/'
        // For commands with '/' (absolute/relative paths), it uses them as-is
        // execvp replaces process image, so all FDs are inherited by new process
        execvp(argv[0], argv);
        
        // If execvp returns, there was an error (should never happen on success)
        if (errno == ENOENT) {
            // Command not found in PATH or file doesn't exist
            fprintf(stderr, "Command not found: %s\n", argv[0]);
            exit(127);
        } else {
            // Other execution error (permission denied, etc.)
            perror("execvp");
            exit(1);
        }
    } else {
        // Parent process
        
        // Wait for child process to complete
        // waitpid() blocks until child terminates, preventing zombie processes
        int status;
        pid_t waited_pid = waitpid(pid, &status, 0);
        
        if (waited_pid < 0) {
            // Error waiting for child
            perror("waitpid");
            return;
        }
        
        // Interpret wait status
        if (WIFEXITED(status)) {
            // Child exited normally
            int exit_code = WEXITSTATUS(status);
            if (exit_code != 0) {
                printf("Exit code: %d\n", exit_code);
            }
        } else if (WIFSIGNALED(status)) {
            // Child was terminated by a signal
            int signal_num = WTERMSIG(status);
            printf("Terminated by signal: %d\n", signal_num);
        } else if (WIFSTOPPED(status)) {
            // Child was stopped by a signal
            int signal_num = WSTOPSIG(status);
            printf("Stopped by signal: %d\n", signal_num);
        }
    }
}

// Execute a single pipeline: command1 | command2
// FD flow: pipe[0]=read, pipe[1]=write
// Child1: stdout -> pipe[1], Child2: stdin <- pipe[0]
// Parent closes both ends after forking to prevent deadlock
void execute_single_pipeline(char** argv1, char** argv2) {
    // Defensive check: validate arguments
    if (argv1 == NULL || argv1[0] == NULL || argv2 == NULL || argv2[0] == NULL) {
        fprintf(stderr, "Error: Invalid pipeline arguments\n");
        return;
    }
    
    // Create pipe: pipefd[0] = read end, pipefd[1] = write end
    // Both ends are open in parent initially
    int pipefd[2];
    if (pipe(pipefd) < 0) {
        perror("pipe");
        return;
    }
    
    // Fork first child (command1) - writes to pipe
    pid_t pid1 = fork();
    if (pid1 < 0) {
        perror("fork");
        // Cleanup: close pipe FDs on fork failure
        close(pipefd[0]);
        close(pipefd[1]);
        return;
    }
    
    if (pid1 == 0) {
        // First child process - executes command1
        // FD flow: Close read end (we don't read from pipe)
        //          Redirect stdout to write end
        //          Close original write end FD
        
        close(pipefd[0]);  // Close read end - child1 doesn't read
        
        // Redirect stdout to write end of pipe
        // After dup2, both pipefd[1] and STDOUT_FILENO point to pipe write end
        if (dup2(pipefd[1], STDOUT_FILENO) < 0) {
            perror("dup2");
            close(pipefd[1]);  // Close on error
            exit(1);
        }
        
        // Close original write end FD (stdout now has its own reference)
        // Critical: Must close to prevent deadlock - if we don't close,
        // pipe write end stays open even after child1 exits
        close(pipefd[1]);
        
        // Handle input redirection for first command (overrides stdin)
        char* input_file = parse_input_redirection(argv1);
        if (input_file != NULL) {
            if (strlen(input_file) == 0) {
                fprintf(stderr, "Error: Missing input filename\n");
                exit(1);
            }
            int fd = open(input_file, O_RDONLY);
            if (fd < 0) {
                perror("open input file");
                exit(1);
            }
            if (dup2(fd, STDIN_FILENO) < 0) {
                perror("dup2");
                close(fd);
                exit(1);
            }
            close(fd);  // Close original FD after dup2
        }
        
        // Validate command exists after parsing
        if (argv1[0] == NULL) {
            fprintf(stderr, "Error: Empty command after parsing\n");
            exit(1);
        }
        
        // Execute first command
        execvp(argv1[0], argv1);
        if (errno == ENOENT) {
            fprintf(stderr, "Command not found: %s\n", argv1[0]);
            exit(127);
        } else {
            perror("execvp");
            exit(1);
        }
    }
    
    // Fork second child (command2) - reads from pipe
    pid_t pid2 = fork();
    if (pid2 < 0) {
        perror("fork");
        // Cleanup: close pipe FDs and wait for pid1 to prevent zombie
        close(pipefd[0]);
        close(pipefd[1]);
        // Wait for pid1 to prevent zombie if fork fails
        int status;
        waitpid(pid1, &status, 0);
        return;
    }
    
    if (pid2 == 0) {
        // Second child process - executes command2
        // FD flow: Close write end (we don't write to pipe)
        //          Redirect stdin to read end
        //          Close original read end FD
        
        close(pipefd[1]);  // Close write end - child2 doesn't write
        
        // Redirect stdin to read end of pipe
        // After dup2, both pipefd[0] and STDIN_FILENO point to pipe read end
        if (dup2(pipefd[0], STDIN_FILENO) < 0) {
            perror("dup2");
            close(pipefd[0]);  // Close on error
            exit(1);
        }
        
        // Close original read end FD (stdin now has its own reference)
        // Critical: Must close to prevent FD leak
        close(pipefd[0]);
        
        // Handle output redirection for second command (overrides stdout)
        char* output_file = parse_output_redirection(argv2);
        if (output_file != NULL) {
            if (strlen(output_file) == 0) {
                fprintf(stderr, "Error: Missing output filename\n");
                exit(1);
            }
            int fd = open(output_file, O_CREAT | O_WRONLY | O_TRUNC, 0644);
            if (fd < 0) {
                perror("open output file");
                exit(1);
            }
            if (dup2(fd, STDOUT_FILENO) < 0) {
                perror("dup2");
                close(fd);
                exit(1);
            }
            close(fd);  // Close original FD after dup2
        }
        
        // Validate command exists after parsing
        if (argv2[0] == NULL) {
            fprintf(stderr, "Error: Empty command after parsing\n");
            exit(1);
        }
        
        // Execute second command
        execvp(argv2[0], argv2);
        if (errno == ENOENT) {
            fprintf(stderr, "Command not found: %s\n", argv2[0]);
            exit(127);
        } else {
            perror("execvp");
            exit(1);
        }
    }
    
    // Parent process
    // Critical: Close both ends of pipe in parent
    // Children have their own copies via dup2, so parent's FDs must be closed
    // If parent doesn't close write end, pipe never sees EOF when child1 exits
    // This causes deadlock - child2 waits forever for input
    close(pipefd[0]);
    close(pipefd[1]);
    
    // Wait for both children to complete (prevents zombies)
    // Order doesn't matter - we wait for both regardless of exit order
    int status1, status2;
    pid_t waited1 = waitpid(pid1, &status1, 0);
    pid_t waited2 = waitpid(pid2, &status2, 0);
    
    // Defensive: check waitpid return values
    if (waited1 < 0) {
        perror("waitpid (command1)");
    }
    if (waited2 < 0) {
        perror("waitpid (command2)");
    }
    
    // Check exit statuses
    if (WIFEXITED(status1) && WEXITSTATUS(status1) != 0) {
        printf("Exit code (command1): %d\n", WEXITSTATUS(status1));
    }
    if (WIFEXITED(status2) && WEXITSTATUS(status2) != 0) {
        printf("Exit code (command2): %d\n", WEXITSTATUS(status2));
    }
}

// Execute a pipeline of commands
void execute_pipeline(char** commands, int num_commands, int is_background) {
    if (num_commands == 0) {
        return;
    }
    
    int pipes[MAX_PIPES][2];
    pid_t pids[MAX_PIPES];
    
    // Create pipes
    for (int i = 0; i < num_commands - 1; i++) {
        if (pipe(pipes[i]) < 0) {
            perror("pipe");
            return;
        }
    }
    
    // Execute each command in the pipeline
    for (int i = 0; i < num_commands; i++) {
        int argc;
        char** args = parse_command(commands[i], &argc);
        
        int input_fd = (i == 0) ? STDIN_FILENO : pipes[i - 1][0];
        int output_fd = (i == num_commands - 1) ? STDOUT_FILENO : pipes[i][1];
        
        // Fork for each command
        pid_t pid = fork();
        
        if (pid < 0) {
            perror("fork");
            free(args);
            return;
        }
        
        if (pid == 0) {
            // Child process
            
            // Set up input
            if (input_fd != STDIN_FILENO) {
                dup2(input_fd, STDIN_FILENO);
                close(input_fd);
            }
            
            // Set up output
            if (output_fd != STDOUT_FILENO) {
                dup2(output_fd, STDOUT_FILENO);
                close(output_fd);
            }
            
            // Close all pipe file descriptors in child
            for (int j = 0; j < num_commands - 1; j++) {
                close(pipes[j][0]);
                close(pipes[j][1]);
            }
            
            // Parse redirection for this command
            char* input_file = NULL;
            char* output_file = NULL;
            int bg_flag = 0;
            argc = parse_redirection(args, argc, &input_file, &output_file, &bg_flag);
            
            // Handle input redirection (overrides pipe input)
            if (input_file != NULL) {
                int fd = open(input_file, O_RDONLY);
                if (fd < 0) {
                    perror("open input file");
                    exit(1);
                }
                dup2(fd, STDIN_FILENO);
                close(fd);
            }
            
            // Handle output redirection (overrides pipe output)
            if (output_file != NULL) {
                int fd = open(output_file, O_CREAT | O_WRONLY | O_TRUNC, 0644);
                if (fd < 0) {
                    perror("open output file");
                    exit(1);
                }
                dup2(fd, STDOUT_FILENO);
                close(fd);
            }
            
            if (argc == 0) {
                exit(0);
            }
            
            // Handle built-in commands
            if (strcmp(args[0], "cd") == 0) {
                if (argc > 1) {
                    if (chdir(args[1]) != 0) {
                        perror("cd");
                    }
                } else {
                    chdir(getenv("HOME"));
                }
                exit(0);
            }
            
            // Resolve command path
            char* command_path = resolve_path(args[0]);
            if (command_path == NULL) {
                fprintf(stderr, "Command not found: %s\n", args[0]);
                exit(127);
            }
            
            // Execute command
            execvp(command_path, args);
            
            // If execvp returns, there was an error
            perror("execvp");
            free(command_path);
            exit(1);
        } else {
            // Parent process
            pids[i] = pid;
            
            // Close pipe ends in parent
            if (i > 0) {
                close(pipes[i - 1][0]);
            }
            if (i < num_commands - 1) {
                close(pipes[i][1]);
            }
        }
        
        free(args);
    }
    
    // Wait for all processes in pipeline to complete
    if (!is_background) {
        for (int i = 0; i < num_commands; i++) {
            int status;
            waitpid(pids[i], &status, 0);
        }
    } else {
        // Background pipeline
        for (int i = 0; i < num_commands && background_count < 100; i++) {
            background_pids[background_count++] = pids[i];
        }
        printf("[%d] Pipeline started\n", background_count);
    }
}

// Clean up zombie processes
void cleanup_zombies(void) {
    pid_t pid;
    int status;
    
    while ((pid = waitpid(-1, &status, WNOHANG)) > 0) {
        // Process exited, status is available
        // Remove from background list if present
        for (int i = 0; i < background_count; i++) {
            if (background_pids[i] == pid) {
                // Shift remaining elements
                for (int j = i; j < background_count - 1; j++) {
                    background_pids[j] = background_pids[j + 1];
                }
                background_count--;
                break;
            }
        }
    }
}

// Signal handler for SIGCHLD
void handle_sigchld(int sig __attribute__((unused))) {
    // Reap zombie processes
    cleanup_zombies();
}


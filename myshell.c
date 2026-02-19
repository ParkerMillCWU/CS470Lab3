#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <ctype.h>

#define MAX_LINE 1024  

/*
    parse the input line into tokens, handling quotes
    return: an array of strings (tokens), each token is an arguement of the command
    param: line: the input line to parse
*/
char** parseLine(char* line)
{
    char *args[1024] = {NULL}; // Temporary array to hold arguments
    int argsIndex = 0; //index of the next argument to be added to args
    int startOfArg = 0; //index of the start of the current argument being parsed
    int endOfArg = 0; //index of the end of the current argument being parsed
    char quotes = 0; //flag to indicate if we are inside quotes or not
    // Iterate through the input line character by character
    for (int i = 0; line[i] != '\0'; i++)
    {
        // If we are inside quotes, we need to look for the closing quote
        if(quotes == 1)
        {
            //closing quote, indicate end of quote and set end of argument
            if(line[i] == '"')
            {
                quotes = 0;
                endOfArg = i;
            }
        }
        // If we are not inside quotes, we need to look for the opening quote or a space
        else{ 
            //opening quote, indicate we are in a quote and set start of argument
            if(line[i] == '"')
            {
                quotes = 1;
                startOfArg = i+1;
            }
            // space, end of the arguement, add the argument to the args array and set start of next argument
            else if(line[i] == ' ')
            {
                // Only add the argument if it is not empty
                if(endOfArg - startOfArg > 0)
                {
                    // Use strndup to create a new string for the argument and add it to the args array
                    args[argsIndex]= strndup(line + startOfArg, endOfArg - startOfArg);
                    // Increment the argsIndex to point to the next position in the args array
                    argsIndex++;  
                }
                // Set the start of the next argument to be the character after the space
                startOfArg = i + 1;
                // Set the end of the next argument to be the same as the start of the next argument
                endOfArg = startOfArg;
            }
            // If we are not inside quotes and we are not at a space, we need to move the end of the argument to the current character
            else
                endOfArg++;
        }
    }
    // After the loop, we need to check if there is an argument at the end without a space after
    if(endOfArg - startOfArg > 0)
    {
        args[argsIndex]= strndup(line + startOfArg, endOfArg - startOfArg);
        argsIndex++;  
    }
    //return a copy of the args array, only containing the arguments
    return memcpy(malloc((argsIndex + 1) * sizeof(char*)), args, (argsIndex + 1) * sizeof(char*));
}

/*
    free the memory allocated for the command arguements array
    param: args: the array of arguments to free
*/
void freeArgs(char* args[])
{
    // Iterate through the args array and free each argument until we reach a NULL pointer
    int i = 0;
    while(args[i] != NULL)
    {
        free(args[i]);
        i++;
    }
}

/*
    check for built-in commands (cd, exit) and execute them if found
    return: 1 if a built-in command was executed, 0 otherwise
    param: args: the array of arguments to check for built-in commands
*/
int CheckBuiltInCommands(char* args[])
{
    // Check for "cd" command
    if(strcmp(args[0], "cd") == 0)
    {
        // If no directory is specified, change to the home directory
        if(args[1] == NULL)
        {
           // Get the home directory from the environment variable and change to it
           const char* homeDir = getenv("HOME");
           if(chdir(homeDir) != 0)
           {
                perror("cd failed");
           }
        }
        // If a directory is specified, change to that directory
        else if(chdir(args[1]) != 0)
        {
            perror("cd failed");
        }
        return 1;
    }
    // Check for "exit" command
    else if(strcmp(args[0], "exit") == 0)
    {
        // Free the memory allocated for the arguments and exit the shell
        freeArgs(args);
        exit(0);
    }
    return 0;
}

// Structure to hold information about input/output redirection
struct RedirectionInfo {
    int fd;
    int type;  // 0 = none, 1 = input, 2 = output
};

// Check for input/output redirection in the command arguments and set up the appropriate file descriptors
struct RedirectionInfo checkRedirection(char* args[])
{
    // Initialize a RedirectionInfo structure to hold the file descriptor and type of redirection
    struct RedirectionInfo redirection = {0, 0};
    // flags variable to hold the flags for the open system call, initialized to 0
    int flags = 0;
    // Iterate through the command arguments to check for redirection symbols
    for(int i = 0; args[i] != NULL; i++)
    {
        // Check for input redirection symbol "<"
        if(strcmp(args[i], "<") == 0)
        {
            // Set the type of redirection to 1 (input) and open the file specified after the "<" symbol with read-only permissions
            redirection.type = 1;
            flags = O_RDONLY;
            redirection.fd = open(args[i+1], flags, 0644);
            if(redirection.fd < 0)  
            {
                perror("open failed");
                exit(1);
            }
            args[i] = NULL;  // Remove redirection from args
            break;
        }
        // Check for output redirection symbol ">" for overwrite and ">>" for append
        else if(strcmp(args[i], ">") == 0)
        {
            redirection.type = 2;
            flags = O_WRONLY | O_CREAT | O_TRUNC;
            redirection.fd = open(args[i+1], flags, 0644);
            if(redirection.fd < 0)
            {
                perror("open failed");
            }
            args[i] = NULL;  // Remove redirection from args
            break;
        }
        else if(strcmp(args[i], ">>") == 0)
        {
            redirection.type = 2;
            flags = O_WRONLY | O_CREAT | O_APPEND;
            redirection.fd = open(args[i+1], flags, 0644);
            if(redirection.fd < 0)  
            {
                perror("open failed");
            }
            args[i] = NULL;  // Remove redirection from args
            break;
        }
    }
    return redirection;
}

/*
    execute external commands with fork, execvp, and waitpid, handling input/output redirection
    param: args: the array of arguments for the command to execute
*/
void executeCommand(char* args[])
{
    // Check for input/output redirection and set up the appropriate file descriptors
    struct RedirectionInfo redirection = checkRedirection(args);
    
    // Fork a child process to execute the command
    pid_t childPid = fork();
    if(childPid < 0){
        perror("fork failed");
        exit(1);
    }

    // In the child process, set up input/output redirection if necessary and execute the command using execvp
    if(childPid == 0){
        //redirection.type == 1 for input redirection, redirection.type == 2 for output redirection
        if(redirection.type == 1)
        {
            // Use dup2 to redirect the standard input to the file descriptor for input redirection
            if(dup2(redirection.fd, STDIN_FILENO) == -1)
            {
                perror("dup2 failed");
            }
            close(redirection.fd);
        }
        // Use dup2 to redirect the standard output to the file descriptor for output redirection
        else if(redirection.type == 2)
        {
            if(dup2(redirection.fd, STDOUT_FILENO) == -1)
            {
                perror("dup2 failed");

            }
            close(redirection.fd);
        }
        // Execute the command using execvp, passing the command arguments.
        if(execvp(args[0], args) == -1)
        {
            printf("unable to run command: %s\n", args[0]);
        }
    }
    // In the parent process, wait for the child process to finish and check its exit status
    int status;
    while(waitpid(childPid, &status, 0) > 0){
        if(WIFEXITED(status)){
            if(WEXITSTATUS(status) != 0){
                printf("child failed with exit code %d\n", WEXITSTATUS(status));
            }
        }
    }
}

int main() {
    char line[MAX_LINE];
    while (1) { 
        printf("myshell> ");
        fflush(stdout);
        if (!fgets(line, sizeof(line), stdin))
            break;   
 
        line[strcspn(line, "\n")] = 0;

        
        if (strlen(line) == 0)
        {
            continue;
        }
        
        // parse the input line into tokens
        char** command = parseLine(line);

        //check for built-in commands (cd, exit)
        if (CheckBuiltInCommands(command))
        {
            freeArgs(command);
            continue;
        }

        //execute external commands with fork, execvp, and waitpid
        executeCommand(command);
        freeArgs(command);
    }

    printf("\nGoodbye!\n");
    return 0;
}
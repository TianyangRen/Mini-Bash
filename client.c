//client.c
/**
 * @file client.c
 * @brief Client Interface and Validator for Client-Server File Retrieval System.
 * 
 * Organized into functional blocks: Includes, Utilities/Handlers, Request Processing, and Main.
 */

// =========================================================================
// INCLUDES & DEFINITIONS
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <ctype.h>

#define DEFAULT_PORT 28080

// =========================================================================
// UTILITY FUNCTIONS
/**
 * @brief Creates the default ~/project directory if it does not exist.
 * 
 * @return void
 */
void create_project_dir() {
    char path[1024];
    snprintf(path, sizeof(path), "%s/project", getenv("HOME"));
    mkdir(path, 0700); 
}

/**
 * @brief Establishes a TCP connection to a specified server IP and port.
 * 
 * @param ip The target server IPv4 address string.
 * @param port The target server port number.
 * @return int The active socket descriptor.
 */
int connect_to_server(const char* ip, int port) {
    int sock = 0;
    struct sockaddr_in serv_addr;
    
    // Allocate network socket file descriptor using IPv4 protocol
    if ((sock = socket(AF_INET, SOCK_STREAM, 0)) < 0) {
        perror("Socket creation error");
        exit(EXIT_FAILURE);
    }
    
    // Assign network target properties
    serv_addr.sin_family = AF_INET;
    serv_addr.sin_port = htons(port);
    
    // Convert string IP representation to binary target address
    if (inet_pton(AF_INET, ip, &serv_addr.sin_addr) <= 0) {
        perror("Invalid address/ Address not supported");
        exit(EXIT_FAILURE);
    }
    
    // Trigger remote connection handshake to destination network node
    if (connect(sock, (struct sockaddr *)&serv_addr, sizeof(serv_addr)) < 0) {
        perror("Connection Failed");
        exit(EXIT_FAILURE);
    }
    return sock;
}

// =========================================================================
// VALIDATION LOGIC
/**
 * @brief Validates if a strictly numeric string is provided.
 * 
 * @param s String to check.
 * @return int 1 if valid purely numeric string, 0 otherwise.
 */
int is_digits(const char *s) {
    if (!s || *s == '\0') return 0;
    while (*s) {
        if (!isdigit(*s)) return 0;
        s++;
    }
    return 1;
}

/**
 * @brief Validates a strict date format string (YYYY-MM-DD).
 * 
 * @param str String representing the date.
 * @return int 1 if the date format and values are valid, 0 otherwise.
 */
int is_valid_date(const char *str) {
    if (strlen(str) != 10) return 0;
    for (int i = 0; i < 10; i++) {
        if (i == 4 || i == 7) {
            if (str[i] != '-') return 0;
        } else {
            if (!isdigit(str[i])) return 0;
        }
    }
    int m = atoi(str + 5);
    int d = atoi(str + 8);
    if (m < 1 || m > 12) return 0;
    if (d < 1 || d > 31) return 0;
    return 1;
}

/**
 * @brief Validates the syntax, argument bounds, and constraint logic of a raw client command.
 * 
 * @param cmd The raw command string.
 * @return int 1 if command syntax meets strict constraints, 0 otherwise.
 */
int validate_command(const char *cmd) {
    char cmd_copy[1024];
    strncpy(cmd_copy, cmd, sizeof(cmd_copy));
    char *args[10];
    int argc = 0;
    
    char *token = strtok(cmd_copy, " \n");
    while (token != NULL && argc < 10) {
        args[argc++] = token;
        token = strtok(NULL, " \n");
    }

    if (argc == 0) return 0;

    if (strcmp(args[0], "dirlist") == 0) {
        if (argc == 2 && (strcmp(args[1], "-a") == 0 || strcmp(args[1], "-t") == 0)) return 1;
        printf("Error: Invalid syntax. Usage: dirlist <-a|-t>\n");
        return 0;
    }
    if (strcmp(args[0], "fn") == 0) {
        if (argc == 2) return 1;
        printf("Error: Invalid syntax. Usage: fn <filename>\n");
        return 0;
    }
    if (strcmp(args[0], "fz") == 0) {
        if (argc == 3) {
            // Must be purely digits before performing conversion
            if (!is_digits(args[1]) || !is_digits(args[2])) {
                printf("Error: Invalid syntax. Usage: fz <size1> <size2> (sizes must be non-negative integers)\n");
                return 0;
            }
            long s1 = atol(args[1]);
            long s2 = atol(args[2]);
            if (s1 >= 0 && s2 >= 0 && s1 <= s2) return 1;
            printf("Error: Invalid syntax. Usage: fz <size1> <size2> (size1 must be <= size2)\n");
            return 0;
        }
        printf("Error: Invalid syntax. Usage: fz <size1> <size2>\n");
        return 0;
    }
    if (strcmp(args[0], "ft") == 0) {
        if (argc >= 2 && argc <= 4) {
            if (argc == 3 && strcmp(args[1], args[2]) == 0) {
                printf("Error: Invalid syntax. Usage: ft <ext1> [ext2] [ext3] (extensions must be unique)\n");
                return 0; 
            }
            if (argc == 4 && (strcmp(args[1], args[2]) == 0 || 
                              strcmp(args[1], args[3]) == 0 || 
                              strcmp(args[2], args[3]) == 0)) {
                printf("Error: Invalid syntax. Usage: ft <ext1> [ext2] [ext3] (extensions must be unique)\n");
                return 0;
            }
            return 1;
        }
        printf("Error: Invalid syntax. Usage: ft <ext1> [ext2] [ext3] (1 to 3 extensions allowed)\n");
        return 0;
    }
    if (strcmp(args[0], "fdb") == 0 || strcmp(args[0], "fda") == 0) {
        if (argc == 2) {
            if (is_valid_date(args[1])) return 1;
            printf("Error: Invalid date format. Usage: %s <date> (date must be YYYY-MM-DD)\n", args[0]);
            return 0;
        }
        printf("Error: Invalid syntax. Usage: %s <date> (date must be YYYY-MM-DD)\n", args[0]);
        return 0;
    }
    if (strcmp(args[0], "quitc") == 0) {
        if (argc == 1) return 1;
        printf("Error: Invalid syntax. Usage: quitc\n");
        return 0;
    }
    printf("Error: Command not recognized. Available commands: dirlist, fn, fz, ft, fdb, fda, quitc\n");
    return 0;
}

// =========================================================================
// MAIN CLIENT PROCESS
/**
 * @brief Entry point for the client executable.
 * 
 * Handles REDIRECT headers seamlessly to switch to mirror nodes. Continuously prompts 
 * the user for commands, validates them, dispatches them across the socket, and 
 * processes incoming custom header streaming (`TEXT` strings & `FILE` tarballs).
 * 
 * @param argc Argument count.
 * @param argv Argument vector (optional: <Server IP> <Port>).
 * @return int 0 on graceful exit.
 */
int main(int argc, char *argv[]) {
    char server_ip[128] = "127.0.0.1";
    int server_port = DEFAULT_PORT;
    if (argc >= 2) {
        strncpy(server_ip, argv[1], sizeof(server_ip) - 1);
    }
    if (argc >= 3) {
        server_port = atoi(argv[2]);
    }

    create_project_dir();
    
    // Establish preliminary connection to the original assigned entry port
    int sock = connect_to_server(server_ip, server_port);
    
    char buffer[2048] = {0};
    int valread = read(sock, buffer, 2048);
    
    // Detect Load Balancing REDIRECT header to switch nodes dynamically
    if (strncmp(buffer, "REDIRECT", 8) == 0) {
        char new_ip[128];
        int new_port;
        // Parse and disconnect the current proxy socket
        sscanf(buffer, "REDIRECT %s %d", new_ip, &new_port);
        close(sock);
        printf("[Client] Redirected to mirror on %s:%d\n", new_ip, new_port);
        // Connect properly to the provided unburdened node
        sock = connect_to_server(new_ip, new_port);
    } else {
        printf("[Client] Connected to main w26server on %s:%d\n", server_ip, server_port);
    }
    
    char command[2048];
    
    while (1) {
        printf("Client> ");
        if (fgets(command, sizeof(command), stdin) == NULL) break;
        
        command[strcspn(command, "\n")] = 0; 
        if (strlen(command) == 0) continue;
        
        if (!validate_command(command)) {
            continue;
        }
        
        send(sock, command, strlen(command), 0);
        
        if (strcmp(command, "quitc") == 0) break;
        
        char header[256];
        int i = 0;
        char c;
        // Parse the dynamic protocol text headers byte-by-byte cleanly halting once hitting '\n' border
        while (read(sock, &c, 1) > 0) {
            if (c == '\n') {
                header[i] = '\0';
                break;
            }
            if (i < 255) header[i++] = c;
        }
        
        // Output routine processing based on binary content signature
        if (strncmp(header, "TEXT", 4) == 0) {
            long length = atol(header + 5);
            char *text_buf = malloc(length + 1);
            long total_read = 0;
            // Drain socket bytes into text stream until full expected length arrives
            while (total_read < length) {
                int r = read(sock, text_buf + total_read, length - total_read);
                if (r <= 0) break;
                total_read += r;
            }
            text_buf[length] = '\0';
            if (strlen(text_buf) > 0) printf("%s\n", text_buf);
            free(text_buf);
        } 
        else if (strncmp(header, "FILE", 4) == 0) {
            long length = atol(header + 5);
            char path[1024];
            snprintf(path, sizeof(path), "%s/project/temp.tar.gz", getenv("HOME"));
            int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0666);
            long total_read = 0;
            char file_buf[4096];
            // Stream chunks directly into a local temp.tar.gz file avoiding heavy memory loads
            while (total_read < length) {
                int to_read = (length - total_read > sizeof(file_buf)) ? sizeof(file_buf) : length - total_read;
                int r = read(sock, file_buf, to_read);
                if (r <= 0) break;
                write(fd, file_buf, r);
                total_read += r;
            }
            close(fd);
            printf("File received and saved to %s\n", path);
        }
    }
    
    close(sock);
    return 0;
}
//w26server.c
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <signal.h>
#include <errno.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <time.h>

#define PORT 28080
#define BUFFER_SIZE 2048

// =========================================================================
// SIGNAL HANDLING
// Reaps zombie child processes generated after concluding client connections
void sigchld_handler(int s) {
    int saved_errno = errno;
    while (waitpid(-1, NULL, WNOHANG) > 0);
    errno = saved_errno;
}

// =========================================================================
// CLIENT REQUEST HANDLER
// Processes individual commands sent from an assigned remote client
void crequest(int client_socket) {
    char buffer[BUFFER_SIZE];
    pid_t pid = getpid(); 
    char dirlist_out[256], files_lst[256], temp_tar[256];
    
    // Assign unique process IDs to temporary files to avoid parallel race collisions
    snprintf(dirlist_out, sizeof(dirlist_out), "/tmp/w26_dirlist_%d.txt", pid);
    snprintf(files_lst, sizeof(files_lst), "/tmp/w26_files_%d.txt", pid);
    snprintf(temp_tar, sizeof(temp_tar), "/tmp/w26_temp_%d.tar.gz", pid);

    while (1) {
        memset(buffer, 0, BUFFER_SIZE);
        int valread = read(client_socket, buffer, BUFFER_SIZE);
        if (valread <= 0) break;
        
        buffer[strcspn(buffer, "\n")] = 0;
        printf("[server on port %d] Received: %s\n", PORT, buffer);
        
        if (strcmp(buffer, "quitc") == 0) {
            break;
        }

        // Tokenize the raw TCP packet string into executable string arguments
        char cmd_copy[BUFFER_SIZE];
        strncpy(cmd_copy, buffer, sizeof(cmd_copy));
        char *args[10];
        int argc = 0;
        char *token = strtok(cmd_copy, " \n");
        while (token != NULL && argc < 10) {
            args[argc++] = token;
            token = strtok(NULL, " \n");
        }

        if (argc == 0) continue;

        char response_header[256];
        int send_file = 0;

        unlink(dirlist_out);
        unlink(files_lst);
        unlink(temp_tar);

        if (strcmp(args[0], "dirlist") == 0) {
            char sys_cmd[1024];
            char output_buf[8192] = {0};
            if (argc < 2 || (strcmp(args[1], "-a") != 0 && strcmp(args[1], "-t") != 0)) {
                strcpy(output_buf, "Invalid argument for dirlist. Use -a or -t\n");
            } else {
                if (strcmp(args[1], "-a") == 0) {
                    snprintf(sys_cmd, sizeof(sys_cmd), "find ~ -mindepth 1 -maxdepth 1 -type d | sort > %s", dirlist_out);
                } else if (strcmp(args[1], "-t") == 0) {
                    // fully synced across all servers: cut -d' ' -f2-
                    snprintf(sys_cmd, sizeof(sys_cmd), "find ~ -mindepth 1 -maxdepth 1 -type d -exec stat -c '%%Y %%n' {} + | sort -n | cut -d' ' -f2- > %s", dirlist_out);
                }
                system(sys_cmd);
                int fd = open(dirlist_out, O_RDONLY);
                if (fd >= 0) {
                    read(fd, output_buf, sizeof(output_buf)-1);
                    close(fd);
                }
            }
            snprintf(response_header, sizeof(response_header), "TEXT %ld\n", strlen(output_buf));
            send(client_socket, response_header, strlen(response_header), 0);
            send(client_socket, output_buf, strlen(output_buf), 0);
        }
        else if (strcmp(args[0], "fn") == 0) {
            char sys_cmd[1024];
            char output_buf[8192] = {0};
            snprintf(sys_cmd, sizeof(sys_cmd), "find ~ -name \"%s\" -print -quit", args[1]);
            FILE *fp = popen(sys_cmd, "r");
            char filepath[512] = {0};
            if (fp) {
                fgets(filepath, sizeof(filepath), fp);
                pclose(fp);
            }
            filepath[strcspn(filepath, "\n")] = 0; 

            if (strlen(filepath) > 0) {
                struct stat st;
                if (stat(filepath, &st) == 0) {
                    char time_buf[64];
                    struct tm *tm_info = localtime(&st.st_mtime);
                    strftime(time_buf, 64, "%Y-%m-%d %H:%M:%S", tm_info);
                    
                    char *filename = strrchr(filepath, '/');
                    if (filename != NULL) filename++; else filename = filepath;

                    // Fully synced: no trailing (Path: %s) output, pure instruction mapping
                    snprintf(output_buf, sizeof(output_buf), "Filename: %s\nSize: %ld bytes\nCreated: %s\nPermissions: %o\n", 
                             filename, st.st_size, time_buf, st.st_mode & 0777);
                } else {
                    strcpy(output_buf, "File not found\n");
                }
            } else {
                strcpy(output_buf, "File not found\n");
            }
            snprintf(response_header, sizeof(response_header), "TEXT %ld\n", strlen(output_buf));
            send(client_socket, response_header, strlen(response_header), 0);
            send(client_socket, output_buf, strlen(output_buf), 0);
        }
        else if (strcmp(args[0], "fz") == 0) {
            char sys_cmd[1024];
            snprintf(sys_cmd, sizeof(sys_cmd), "find ~ -type f ! -size -%sc ! -size +%sc -print > %s", args[1], args[2], files_lst);
            system(sys_cmd);
            send_file = 1;
        }
        else if (strcmp(args[0], "ft") == 0) {
            char sys_cmd[1024];
            char exts[512] = "";
            for (int i=1; i<argc; i++) {
                char part[128];
                snprintf(part, sizeof(part), "-name \"*.%s\" %s ", args[i], (i<argc-1)?"-o":"");
                strcat(exts, part);
            }
            snprintf(sys_cmd, sizeof(sys_cmd), "find ~ -type f \\( %s \\) -print > %s", exts, files_lst);
            system(sys_cmd);
            send_file = 1;
        }
        else if (strcmp(args[0], "fdb") == 0) {
            char sys_cmd[1024];
            snprintf(sys_cmd, sizeof(sys_cmd), "find ~ -type f ! -newermt \"%s 23:59:59\" -print > %s", args[1], files_lst);
            system(sys_cmd);
            send_file = 1;
        }
        else if (strcmp(args[0], "fda") == 0) {
            char sys_cmd[1024];
            snprintf(sys_cmd, sizeof(sys_cmd), "find ~ -type f -newermt \"%s 00:00:00\" -print > %s", args[1], files_lst);
            system(sys_cmd);
            send_file = 1;
        }

        // If a file archival command was invoked, compress the generated list into a tarball
        if (send_file) {
            char tar_cmd[1024];
            // Archive the files listed inside files_lst into a tar zip while hiding permission denied errors
            snprintf(tar_cmd, sizeof(tar_cmd), "tar -czf %s -T %s 2>/dev/null", temp_tar, files_lst);
            
            struct stat st;
            if (stat(files_lst, &st) == 0 && st.st_size > 0) {
                system(tar_cmd);
                // Ensure tarball creation succeeded, formulate standard binary file response header
                if (stat(temp_tar, &st) == 0) {
                    snprintf(response_header, sizeof(response_header), "FILE %ld\n", st.st_size);
                    send(client_socket, response_header, strlen(response_header), 0);
                    int fd = open(temp_tar, O_RDONLY);
                    char file_buf[4096];
                    int r;
                    // Stream out the archive block by block
                    while((r = read(fd, file_buf, sizeof(file_buf))) > 0) {
                        send(client_socket, file_buf, r, 0);
                    }
                    close(fd);
                } else {
                    char *err = "No file found\n";
                    snprintf(response_header, sizeof(response_header), "TEXT %ld\n", strlen(err));
                    send(client_socket, response_header, strlen(response_header), 0);
                    send(client_socket, err, strlen(err), 0);
                }
            } else {
                char *err = "No file found\n";
                snprintf(response_header, sizeof(response_header), "TEXT %ld\n", strlen(err));
                send(client_socket, response_header, strlen(response_header), 0);
                send(client_socket, err, strlen(err), 0);
            }
        }
        unlink(dirlist_out);
        unlink(files_lst);
        unlink(temp_tar);
    }
    close(client_socket);
    printf("[server on port %d] Client disconnected.\n", PORT);
    exit(0);
}

// =========================================================================
// MAIN ROUTINE & LOAD BALANCING

/**
 * @brief Entry point. Initializes the server socket and load-balances incoming connections.
 * 
 * Uses strict cyclic load-balancing to distribute connections to w26server, mirror1, and mirror2.
 * Mirrors do not load balance, but purely fork and execute `crequest`.
 * 
 * @param argc Count of command-line arguments.
 * @param argv Array of command-line arguments.
 * @return int 0 on success, EXIT_FAILURE on error.
 */
int main(int argc, char *argv[]) {
    int server_fd, new_socket;
    struct sockaddr_in address;
    int opt = 1;
    int addrlen = sizeof(address);

    int connection_count = 1;
    char *mirror1_ip = "127.0.0.1";
    char *mirror2_ip = "127.0.0.1";

    if (argc >= 3) {
        mirror1_ip = argv[1];
        mirror2_ip = argv[2];
        printf("Using mirrors IPs: M1=%s, M2=%s\n", mirror1_ip, mirror2_ip);
    }

    struct sigaction sa;
    sa.sa_handler = sigchld_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART;
    if (sigaction(SIGCHLD, &sa, NULL) == -1) {
        perror("sigaction");
        exit(1);
    }

    if ((server_fd = socket(AF_INET, SOCK_STREAM, 0)) == 0) {
        perror("socket failed");
        exit(EXIT_FAILURE);
    }

    if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR | SO_REUSEPORT, &opt, sizeof(opt))) {
        perror("setsockopt");
        exit(EXIT_FAILURE);
    }

    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;
    address.sin_port = htons(PORT);

    if (bind(server_fd, (struct sockaddr *)&address, sizeof(address)) < 0) {
        perror("bind failed");
        exit(EXIT_FAILURE);
    }

    if (listen(server_fd, 10) < 0) {
        perror("listen");
        exit(EXIT_FAILURE);
    }
    
    printf("Server listening on port %d\n", PORT);

    while (1) {
        if ((new_socket = accept(server_fd, (struct sockaddr *)&address, (socklen_t*)&addrlen)) < 0) {
            perror("accept");
            continue;
        }

        int target_port = PORT;
        char target_ip[64] = "127.0.0.1"; 
        int is_stay = 0;
        
        // Cyclic load balancing logic routing clients equally among this main node and mirror nodes
        if (connection_count == 1 || connection_count == 2) {
            target_port = 28080;
            is_stay = 1;
        }
        else if (connection_count == 3 || connection_count == 4) {
            target_port = 28081;
            strcpy(target_ip, mirror1_ip);
        }
        else if (connection_count == 5 || connection_count == 6) {
            target_port = 28082;
            strcpy(target_ip, mirror2_ip);
        }
        else {
            int rem = (connection_count - 7) % 3;
            if (rem == 0) { target_port = 28080; is_stay = 1; }
            else if (rem == 1) { target_port = 28081; strcpy(target_ip, mirror1_ip); }
            else { target_port = 28082; strcpy(target_ip, mirror2_ip); }
        }

        if (is_stay) {
            send(new_socket, "STAY", 4, 0); 
            if (fork() == 0) {
                close(server_fd);
                crequest(new_socket);
            }
        } else {
            char redir[128];
            snprintf(redir, sizeof(redir), "REDIRECT %s %d", target_ip, target_port);
            send(new_socket, redir, strlen(redir), 0);
        }
        
        close(new_socket);
        connection_count++;

    }
    return 0;
}
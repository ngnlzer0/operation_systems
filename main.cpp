#include <iostream>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <cstring>
#include <cmath>
#include <sys/select.h>
#include <sys/wait.h>
#include <signal.h>
#include <string>

struct Packet {
    int status;       // 0=OK, 1=FAIL
    char data[256];   
};

pid_t pid1 = -1, pid2 = -1;
int sock1 = -1, sock2 = -1;

void cleanup_and_exit(int signum) {
    std::cout << "\n[System] Shutting down workers...\n";
    if (pid1 > 0) kill(pid1, SIGKILL);
    if (pid2 > 0) kill(pid2, SIGKILL);
    wait(nullptr);
    wait(nullptr);
    exit(signum);
}

void run_worker_process(int port) {
    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    int opt = 1;
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(port);

    if (bind(server_fd, (sockaddr*)&addr, sizeof(addr)) < 0) exit(1);
    listen(server_fd, 1);

    while (true) {
        int client_sock = accept(server_fd, nullptr, nullptr);
        if (client_sock < 0) continue;

        while (true) {
            double x;
            int bytes = read(client_sock, &x, sizeof(x));
            if (bytes <= 0) break;

            Packet res{};
            res.status = 0;
            memset(res.data, 0, sizeof(res.data));

            if (x == 0) {
                res.status = 1;
                snprintf(res.data, sizeof(res.data), "Error: Zero argument");
            } 
            else if (x < 0) {
                sleep(10);
            } 
            else {
                sleep(1);
                if (port == 5001) {
                    double val = x * 2.0;
                    snprintf(res.data, sizeof(res.data), "f(%.0f)=%.0f", x, val);
                } else {
                    double val = x * x;
                    snprintf(res.data, sizeof(res.data), "g(%.0f)=%.0f", x, val);
                }
            }
            write(client_sock, &res, sizeof(res));
        }
        close(client_sock);
    }
}

int connect_with_retry(int port) {
    int sock = -1;
    int retries = 20;
    while (retries--) {
        sock = socket(AF_INET, SOCK_STREAM, 0);
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(port);
        inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
        if (connect(sock, (sockaddr*)&addr, sizeof(addr)) == 0) return sock;
        close(sock);
        usleep(100000);
    }
    return -1;
}

int main() {
    signal(SIGINT, cleanup_and_exit);

    pid1 = fork();
    if (pid1 == 0) { run_worker_process(5001); exit(0); }
    pid2 = fork();
    if (pid2 == 0) { run_worker_process(5002); exit(0); }

    usleep(200000);
    sock1 = connect_with_retry(5001);
    sock2 = connect_with_retry(5002);
    
    if (sock1 < 0 || sock2 < 0) cleanup_and_exit(1);

    while (true) {
        std::cout << "\n========================================\n";
        std::cout << "Enter number X (e.g. 5, 10, -1) or 'q' to quit: ";
        
        std::string input;
        std::getline(std::cin, input);
        
        if (input == "q" || input == "exit") break;
        if (input.empty()) continue; 

        double x;
        try { 
            x = std::stod(input); 
        } catch (...) { 
            std::cout << ">> Invalid input! Please enter a number.\n";
            continue; 
        }

        write(sock1, &x, sizeof(x));
        write(sock2, &x, sizeof(x));
        std::cout << "[Manager] Task sent...\n";

        Packet res1{}, res2{};
        bool got1 = false, got2 = false;
        int consecutive_timeouts = 0;
        bool task_success = true;

        while (!got1 || !got2) {
            fd_set readfds;
            FD_ZERO(&readfds);
            int max_sd = 0;

            if (!got1) { FD_SET(sock1, &readfds); if (sock1 > max_sd) max_sd = sock1; }
            if (!got2) { FD_SET(sock2, &readfds); if (sock2 > max_sd) max_sd = sock2; }

            struct timeval tv{2, 0};
            int activity = select(max_sd + 1, &readfds, nullptr, nullptr, &tv);

            if (activity == 0) {
                consecutive_timeouts++;
                if (consecutive_timeouts >= 2) {
                    std::cout << ">> Too slow. Cancel? (y/n): ";
                    char ans; 
                    std::string ans_str;
                    std::getline(std::cin, ans_str);
                    if (!ans_str.empty() && ans_str[0] == 'y') {
                        task_success = false;
                        break;
                    }
                    consecutive_timeouts = 0;
                }
                continue;
            }

            if (!got1 && FD_ISSET(sock1, &readfds)) {
                read(sock1, &res1, sizeof(res1));
                got1 = true;
                if (res1.status != 0) {
                    std::cout << "[Error Worker 1] " << res1.data << "\n";
                    task_success = false;
                    break;
                }
            }

            if (!got2 && FD_ISSET(sock2, &readfds)) {
                read(sock2, &res2, sizeof(res2));
                got2 = true;
                if (res2.status != 0) {
                    std::cout << "[Error Worker 2] " << res2.data << "\n";
                    task_success = false;
                    break;
                }
            }
        }

        if (task_success) {
            std::cout << "----------------------------------------\n";
            std::cout << "Result 1: \"" << res1.data << "\"\n";
            std::cout << "Result 2: \"" << res2.data << "\"\n";
            
            std::string combined = std::string(res1.data) + " & " + std::string(res2.data);
            std::cout << "FINAL CONCATENATION: [" << combined << "]\n";
        } else {
            std::cout << "Task cancelled or failed. Ready for next input.\n";
        }
    }

    cleanup_and_exit(0);
    return 0;
}
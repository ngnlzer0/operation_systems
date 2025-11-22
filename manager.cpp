#include <iostream>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <vector>
#include <cstring>
#include <sys/select.h> // Головна бібліотека для мультиплексування

// Допоміжна функція для підключення до Воркера
int connect_to_worker(int port) {
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) return -1;

    struct sockaddr_in serv_addr;
    serv_addr.sin_family = AF_INET;
    serv_addr.sin_port = htons(port);
    
    // Підключаємося до localhost (127.0.0.1)
    if (inet_pton(AF_INET, "127.0.0.1", &serv_addr.sin_addr) <= 0) return -1;

    if (connect(sock, (struct sockaddr *)&serv_addr, sizeof(serv_addr)) < 0) {
        std::cerr << "Connection failed to port " << port << "\n";
        return -1;
    }
    return sock;
}

int main() {
    int x;
    std::cout << "Enter value for x: ";
    std::cin >> x;

    std::cout << "[Manager] Connecting to workers...\n";
    
    // 1. Підключаємося до обох процесів
    int sock1 = connect_to_worker(5001);
    int sock2 = connect_to_worker(5002);

    if (sock1 < 0 || sock2 < 0) {
        std::cerr << "Error: Make sure ./worker 5001 and ./worker 5002 are running!\n";
        return 1;
    }

    // 2. Відправляємо дані (НЕ ЧЕКАЮЧИ відповіді)
    write(sock1, &x, sizeof(x));
    write(sock2, &x, sizeof(x));
    std::cout << "[Manager] Data sent to both workers. Waiting for results...\n";

    double res1 = 0, res2 = 0;
    bool got1 = false, got2 = false;

    // 3. ГОЛОВНИЙ ЦИКЛ МУЛЬТИПЛЕКСУВАННЯ
    while (!got1 || !got2) {
        fd_set readfds;
        FD_ZERO(&readfds); // Очищуємо набір дескрипторів
        int max_sd = 0;

        // Додаємо в набір тільки ті сокети, від яких ще не отримали відповідь
        if (!got1) {
            FD_SET(sock1, &readfds);
            if (sock1 > max_sd) max_sd = sock1;
        }
        if (!got2) {
            FD_SET(sock2, &readfds);
            if (sock2 > max_sd) max_sd = sock2;
        }

        // select() блокує програму, поки ХОЧА Б ОДИН сокет не стане доступним для читання
        // Це і є "нетривіальна логіка" — ми не крутимо CPU в циклі
        int activity = select(max_sd + 1, &readfds, NULL, NULL, NULL);

        if (activity < 0) {
            std::cerr << "Select error\n";
            break;
        }

        // Перевіряємо Worker 1
        if (!got1 && FD_ISSET(sock1, &readfds)) {
            int bytes = read(sock1, &res1, sizeof(res1));
            if (bytes > 0) {
                std::cout << "[Manager] Received from fn1: " << res1 << "\n";
                got1 = true;
                close(sock1); // Закриваємо з'єднання, щоб звільнити ресурс
            }
        }

        // Перевіряємо Worker 2
        if (!got2 && FD_ISSET(sock2, &readfds)) {
            int bytes = read(sock2, &res2, sizeof(res2));
            if (bytes > 0) {
                std::cout << "[Manager] Received from fn2: " << res2 << "\n";
                got2 = true;
                close(sock2);
            }
        }
    }

    // 4. Агрегація результату
    // Наприклад, бінарна операція "Сума"
    double final_result = res1 + res2;
    std::cout << "--------------------------------\n";
    std::cout << "Final Result (fn1 + fn2): " << final_result << "\n";

    return 0;
}

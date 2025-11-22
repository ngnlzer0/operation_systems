#include <iostream>
#include <unistd.h>
#include <netinet/in.h>
#include <cstring>
#include <cmath>

// Функція для емуляції різних обчислень
double calculate_function(int x, int port) {
    // Імітуємо "важкі" обчислення затримкою
    // fn1 (порт 5001) спить 2 сек, fn2 (порт 5002) спить 4 сек.
    // Це доведе викладачу, що процеси працюють паралельно!
    int sleep_time = (port % 10) * 2; 
    std::cout << "[Worker " << port << "] Processing x=" << x << " (sleeping " << sleep_time << "s)...\n";
    sleep(sleep_time);

    if (port == 5001) return x * 2.0;       // fn1(x) = 2x
    if (port == 5002) return std::pow(x, 2); // fn2(x) = x^2
    return 0;
}

int main(int argc, char *argv[]) {
    if (argc < 2) {
        std::cerr << "Usage: ./worker <PORT>\n";
        return 1;
    }
    
    int port = std::stoi(argv[1]);
    int server_fd, new_socket;
    struct sockaddr_in address;
    int opt = 1;
    int addrlen = sizeof(address);

    // 1. Створення сокету
    if ((server_fd = socket(AF_INET, SOCK_STREAM, 0)) == 0) {
        perror("socket failed");
        exit(EXIT_FAILURE);
    }

    // Налаштування опцій (щоб можна було швидко перезапустити сервер на тому ж порту)
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY; // Слухаємо на всіх інтерфейсах
    address.sin_port = htons(port);

    // 2. Прив'язка (Bind)
    if (bind(server_fd, (struct sockaddr *)&address, sizeof(address)) < 0) {
        perror("bind failed");
        exit(EXIT_FAILURE);
    }

    // 3. Прослуховування (Listen)
    if (listen(server_fd, 3) < 0) {
        perror("listen");
        exit(EXIT_FAILURE);
    }

    std::cout << "Worker running on port " << port << "...\n";

    // Основний цикл сервера
    while (true) {
        // Блокуємося, поки Менеджер не підключиться
        if ((new_socket = accept(server_fd, (struct sockaddr *)&address, (socklen_t*)&addrlen)) < 0) {
            perror("accept");
            continue;
        }

        int x;
        // Читаємо аргумент від Менеджера
        read(new_socket, &x, sizeof(x));

        // Обчислюємо
        double result = calculate_function(x, port);

        // Відправляємо результат назад
        write(new_socket, &result, sizeof(result));
        
        std::cout << "[Worker " << port << "] Sent result: " << result << "\n";
        close(new_socket);
    }
    return 0;
}

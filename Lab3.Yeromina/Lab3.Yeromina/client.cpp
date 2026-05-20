#include <iostream>
#include <string>
#include <pthread.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <cstring>
#include <cstdio> // Для виводу системних помилок

using namespace std;

const int TCP_PORT = 9099;

void* receiveThread(void* arg) {
    int sock = *(int*)arg;
    char buffer[1024];

    while (true) {
        memset(buffer, 0, sizeof(buffer));
        ssize_t bytes = recv(sock, buffer, sizeof(buffer) - 1, 0);
        if (bytes <= 0) {
            cout << "\n[Помилка] З'єднання з сервером втрачено." << endl;
            exit(1);
        }
        cout << "\n" << buffer << "\n> " << flush;
    }
    return nullptr;
}

int main() {
    string username;
    cout << "Введіть ваше ім'я для чату: ";
    getline(cin, username);

    cout << "[Пошук] Підключення до локального сервера..." << endl;

    string server_ip = "127.0.0.1";

    int tcp_sock = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in server_addr{};
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = inet_addr(server_ip.c_str());
    server_addr.sin_port = htons(TCP_PORT);

    if (connect(tcp_sock, (sockaddr*)&server_addr, sizeof(server_addr)) < 0) {
        perror("\nСистемна помилка (ось чому не пускає)");
        cout << "[Помилка] Не вдалося підключитися. Перевір, чи працює сервер!" << endl;
        return 1;
    }

    cout << "[Успіх] Знайдено сервер за IP-адресою: " << server_ip << endl;
    cout << "--- Ви успішно приєдналися до форуму! ---" << endl;

    pthread_t recv_thread;
    pthread_create(&recv_thread, nullptr, receiveThread, &tcp_sock);

    string message;
    while (true) {
        cout << "> ";
        getline(cin, message);
        if (message == "exit") break;

        string full_msg = "[" + username + "]: " + message;
        send(tcp_sock, full_msg.c_str(), full_msg.length(), 0);
    }

    close(tcp_sock);
    return 0;
}

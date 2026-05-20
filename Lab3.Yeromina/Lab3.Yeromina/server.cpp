#include <iostream>
#include <vector>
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
const int UDP_PORT = 9098;

pthread_mutex_t clients_mutex = PTHREAD_MUTEX_INITIALIZER;
vector<int> client_sockets;

void* broadcastThread(void* arg) {
    int udp_sock = socket(AF_INET, SOCK_DGRAM, 0);
    int broadcastEnable = 1;
    setsockopt(udp_sock, SOL_SOCKET, SO_BROADCAST, &broadcastEnable, sizeof(broadcastEnable));

    sockaddr_in broadcast_addr{};
    broadcast_addr.sin_family = AF_INET;
    broadcast_addr.sin_port = htons(UDP_PORT);
    broadcast_addr.sin_addr.s_addr = inet_addr("127.0.0.1");

    string msg = "CHAT_SERVER_HERE";
    cout << "[UDP Бродкаст] Сервер почав трансляцію..." << endl;

    while (true) {
        sendto(udp_sock, msg.c_str(), msg.length(), 0, (sockaddr*)&broadcast_addr, sizeof(broadcast_addr));
        sleep(2);
    }
    return nullptr;
}

void* handleClientThread(void* arg) {
    int client_sock = *(int*)arg;
    delete (int*)arg;

    char buffer[1024];
    while (true) {
        memset(buffer, 0, sizeof(buffer));
        ssize_t bytes_received = recv(client_sock, buffer, sizeof(buffer) - 1, 0);

        if (bytes_received <= 0) {
            cout << "[Сервер] Клієнт відключився." << endl;
            close(client_sock);

            pthread_mutex_lock(&clients_mutex);
            for (auto it = client_sockets.begin(); it != client_sockets.end(); ++it) {
                if (*it == client_sock) {
                    client_sockets.erase(it);
                    break;
                }
            }
            pthread_mutex_unlock(&clients_mutex);
            break;
        }

        pthread_mutex_lock(&clients_mutex);
        for (int sock : client_sockets) {
            if (sock != client_sock) {
                send(sock, buffer, bytes_received, 0);
            }
        }
        pthread_mutex_unlock(&clients_mutex);
    }
    return nullptr;
}

int main() {
    pthread_t udp_thread;
    pthread_create(&udp_thread, nullptr, broadcastThread, nullptr);

    int server_sock = socket(AF_INET, SOCK_STREAM, 0);
    int opt = 1;
    setsockopt(server_sock, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    sockaddr_in server_addr{};
    server_addr.sin_family = AF_INET;
    // Явно кажемо серверу слухати ТІЛЬКИ локально
    server_addr.sin_addr.s_addr = inet_addr("127.0.0.1");
    server_addr.sin_port = htons(TCP_PORT);

    if (::bind(server_sock, (sockaddr*)&server_addr, sizeof(server_addr)) < 0) {
        perror("Помилка bind (порт зайнято)");
        return 1;
    }

    if (listen(server_sock, 10) < 0) {
        perror("Помилка listen");
        return 1;
    }

    cout << "[Сервер] TCP Сервер чату запущено на порту " << TCP_PORT << ". Очікування клієнтів..." << endl;

    while (true) {
        sockaddr_in client_addr{};
        socklen_t client_len = sizeof(client_addr);
        int* client_sock = new int(accept(server_sock, (sockaddr*)&client_addr, &client_len));

        if (*client_sock < 0) {
            perror("Помилка accept");
            delete client_sock;
            continue;
        }

        cout << "[Сервер] Нове підключення!" << endl;

        pthread_mutex_lock(&clients_mutex);
        client_sockets.push_back(*client_sock);
        pthread_mutex_unlock(&clients_mutex);

        pthread_t client_thread;
        pthread_create(&client_thread, nullptr, handleClientThread, client_sock);
        pthread_detach(client_thread);
    }
    return 0;
}

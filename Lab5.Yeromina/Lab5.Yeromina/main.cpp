#include <iostream>
#include <unistd.h>
#include <sys/wait.h>
#include <semaphore.h>
#include <fcntl.h>
#include <vector>
#include <string>

using namespace std;

int main() {
    cout << "--- Лабораторна робота №5 ---" << endl;
    cout << "Проблема: Справжнє Нескінченне відтермінування (Голодування)" << endl;
    cout << "--------------------------------------------------\n" << endl;

    sem_unlink("/lab5_starvation_sem");
    sem_t* shared_sem = sem_open("/lab5_starvation_sem", O_CREAT, 0666, 1);
    if (shared_sem == SEM_FAILED) {
        perror("Помилка створення семафора");
        return 1;
    }

    int num_greedy = 4;
    vector<pid_t> greedy_pids;

    // --- СТВОРЕННЯ ЖАДІБНИХ ПРОЦЕСІВ ---
    for (int g = 1; g <= num_greedy; g++) {
        pid_t pid = fork();
        
        if (pid == 0) {
            for (int i = 1; i <= 4; i++) {
                sem_wait(shared_sem); // Стають у чергу ОС
                
                cout << "[Жадібний " << g << "] Захопив ресурс! Працюю... (" << i << "/4)\n" << flush;
                usleep(100000);
                
                sem_post(shared_sem);
                usleep(100);
            }
            return 0;
        } else {
            greedy_pids.push_back(pid);
        }
    }

    // --- СТВОРЕННЯ БІДНОГО ПРОЦЕСУ ---
    pid_t victim_pid = fork();

    if (victim_pid == 0) {
        usleep(50000);

        cout << "[Бідний процес] Дуже чекаю на доступ до ресурсу...\n" << flush;
        
        while (sem_trywait(shared_sem) != 0) {
            usleep(50000);
        }
        
        cout << "[Бідний процес] НАРЕШТІ отримав ресурс! Виконую роботу...\n" << flush;
        usleep(200000);
        
        sem_post(shared_sem);
        return 0;
    }

    // Головний процес чекає на завершення всіх дітей
    for (pid_t p : greedy_pids) {
        waitpid(p, nullptr, 0);
    }
    waitpid(victim_pid, nullptr, 0);

    cout << "\n[Головний процес] Всі дочірні процеси завершили роботу." << endl;

    sem_close(shared_sem);
    sem_unlink("/lab5_starvation_sem");

    return 0;
}

#include <iostream>
#include <vector>
#include <unistd.h>
#include <semaphore.h>
#include <fcntl.h>
#include <sys/wait.h>
#include <signal.h>

using namespace std;

// Константи
const char* INSTANCE_LOCK = "/lab1_singleton";
const char* WORKER_LIMIT = "/lab1_semaphore";
const int TOTAL_PROCS = 10;
const int MAX_CONCURRENT = 3;

void run_child(int id, sem_t* sem_limit) {
    // Очікування дозволу від семафора
    sem_wait(sem_limit);
    
    printf("[Процес %d] Запущено (PID: %d)\n", id, getpid());
    
    // Імітація роботи
    sleep(2);
    
    printf("[Процес %d] Завершено\n", id);
    
    // Звільнення місця
    sem_post(sem_limit);
    exit(0);
}

int main() {
    // 1. Singleton: перевірка чи запущена програма
    sem_t* singleton = sem_open(INSTANCE_LOCK, O_CREAT | O_EXCL, 0644, 1);
    if (singleton == SEM_FAILED) {
        cout << "Помилка: Програма вже запущена іншим користувачем чи процесом." << endl;
        return 1;
    }

    // 2. Семафор для обмеження до 3-х процесів
    sem_unlink(WORKER_LIMIT); // очистимо старий, якщо лишився
    sem_t* sem_limit = sem_open(WORKER_LIMIT, O_CREAT, 0644, MAX_CONCURRENT);

    vector<pid_t> pids;
    cout << "--- Запуск 10 процесів (ліміт одночасно: 3) ---" << endl;

    for (int i = 1; i <= TOTAL_PROCS; ++i) {
        pid_t p = fork();
        if (p == 0) {
            run_child(i, sem_limit);
        } else if (p > 0) {
            pids.push_back(p);
        }
    }

    // 3. Таймер: очікування 5 секунд
    cout << "\nГоловний процес: чекаю 5 секунд за таймером...\n" << endl;
    sleep(5);

    // 4. Перевірка стану 
    cout << "--- Стан процесів після таймера ---" << endl;
    int finished_count = 0;
    for (pid_t p : pids) {
        if (waitpid(p, nullptr, WNOHANG) != 0) {
            cout << "Процес PID " << p << ": ЗАВЕРШЕНО (сигнальний стан)" << endl;
            finished_count++;
        } else {
            cout << "Процес PID " << p << ": ЩЕ ПРАЦЮЄ" << endl;
        }
    }

    // Очищення ресурсів
    for (pid_t p : pids) waitpid(p, nullptr, 0); // чекаємо всіх решту
    
    sem_close(singleton);
    sem_unlink(INSTANCE_LOCK);
    sem_close(sem_limit);
    sem_unlink(WORKER_LIMIT);

    cout << "\nРоботу завершено. Всього завершилось: " << finished_count << "/10" << endl;
    return 0;
}

#include <iostream>
#include <vector>
#include <pthread.h>
#include <unistd.h>

using namespace std;

pthread_mutex_t mtx = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t cond = PTHREAD_COND_INITIALIZER;
int finished_threads = 0;

// Анонімний канал (pipe) для передачі даних
int pipe_fd[2];

int next_available_col = 0;

int matrix[4][4] = {
    { 2, -1, 3, 0 },
    { 4, 1, 2, 1 },
    { 0, -2, 3, -1 },
    { 1, 2, -1, 2 }
};

// Допоміжна функція: обчислення визначника 3x3
int det3x3(int m[3][3]) {
    return m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1])
         - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0])
         + m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
}

// ФУНКЦІЯ РОБОЧИХ ПОТОКІВ
void* peerWorker(void* arg) {
    long thread_id = (long)arg;
    int my_col = -1;

    // --- САМОСТІЙНИЙ ВИБІР ЗАВДАННЯ ---
    pthread_mutex_lock(&mtx);
    if (next_available_col < 4) {
        my_col = next_available_col;
        next_available_col++;
    }
    pthread_mutex_unlock(&mtx);

    if (my_col == -1) return nullptr;

    // --- ОБЧИСЛЕННЯ ---
    int sub[3][3];
    int sub_i = 0;
    for (int i = 1; i < 4; i++) {
        int sub_j = 0;
        for (int j = 0; j < 4; j++) {
            if (j == my_col) continue;
            sub[sub_i][sub_j] = matrix[i][j];
            sub_j++;
        }
        sub_i++;
    }

    // Обчислюємо мінор і домножуємо на елемент першого рядка та відповідний знак
    int sign = (my_col % 2 == 0) ? 1 : -1;
    int partial_det = sign * matrix[0][my_col] * det3x3(sub);

    // --- СИНХРОНІЗАЦІЯ І ПЕРЕДАЧА ---
    pthread_mutex_lock(&mtx);

    write(pipe_fd[1], &partial_det, sizeof(int));
    cout << "[Вузол " << thread_id << "] Самостійно взяв стовпець " << my_col
         << ", обчислив: " << partial_det << " і передав у pipe." << endl;

    // Координація "Фініш-Старт"
    finished_threads++;
    if (finished_threads == 4) {
        pthread_cond_signal(&cond);
    }
    
    pthread_mutex_unlock(&mtx);

    return nullptr;
}

int main() {
    cout << "--- Лабораторна робота №4 ---" << endl;
    cout << "Модель: Справжні Рівноправні вузли" << endl;
    cout << "Координація: Фініш-Старт\n" << endl;

    if (pipe(pipe_fd) == -1) {
        perror("Помилка створення pipe");
        return 1;
    }
    
    pthread_t threads[4];

    for (long i = 0; i < 4; i++) {
        pthread_create(&threads[i], nullptr, peerWorker, (void*)i);
    }

    // --- КООРДИНАЦІЯ: ФІНІШ-СТАРТ ---
    pthread_mutex_lock(&mtx);
    while (finished_threads < 4) {
        pthread_cond_wait(&cond, &mtx);
    }
    pthread_mutex_unlock(&mtx);

    cout << "\n[Головний потік] Всі вузли ФІНІШУВАЛИ. СТАРТ збирання даних з каналу..." << endl;

    int total_determinant = 0;
    for (int i = 0; i < 4; i++) {
        int partial;
        read(pipe_fd[0], &partial, sizeof(int));
        total_determinant += partial;
    }

    cout << "\nОстаточний визначник матриці 4x4: " << total_determinant << endl;

    // Прибирання
    for (int i = 0; i < 4; i++) {
        pthread_join(threads[i], nullptr);
    }
    close(pipe_fd[0]);
    close(pipe_fd[1]);
    
    pthread_mutex_destroy(&mtx);
    pthread_cond_destroy(&cond);

    return 0;
}

#include <iostream>
#include <string>
#include <pthread.h>
#include <unistd.h>
#include <sys/mman.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <cstring>
#include <cstdio>
#include <sched.h>
#include <vector>

using namespace std;


// Аналог Windows AutoResetEvent (Подія з автоматичним скиданням)
class AutoResetEvent {
private:
    pthread_mutex_t mutex_;
    pthread_cond_t cond_;
    bool signaled_;
public:
    AutoResetEvent(bool initialState = false) : signaled_(initialState) {
        pthread_mutex_init(&mutex_, nullptr);
        pthread_cond_init(&cond_, nullptr);
    }
    ~AutoResetEvent() {
        pthread_mutex_destroy(&mutex_);
        pthread_cond_destroy(&cond_);
    }
    void wait() {
        pthread_mutex_lock(&mutex_);
        while (!signaled_) pthread_cond_wait(&cond_, &mutex_);
        signaled_ = false; // Автоматичне скидання стану
        pthread_mutex_unlock(&mutex_);
    }
    void set() {
        pthread_mutex_lock(&mutex_);
        signaled_ = true;
        pthread_cond_signal(&cond_); // Пробудження одного потоку
        pthread_mutex_unlock(&mutex_);
    }
};

//  (Семафор-лічильник)
class CountingSemaphore {
private:
    pthread_mutex_t mutex_;
    pthread_cond_t cond_;
    int count_;
public:
    CountingSemaphore(int initialCount = 0) : count_(initialCount) {
        pthread_mutex_init(&mutex_, nullptr);
        pthread_cond_init(&cond_, nullptr);
    }
    ~CountingSemaphore() {
        pthread_mutex_destroy(&mutex_);
        pthread_cond_destroy(&cond_);
    }
    void acquire() {
        pthread_mutex_lock(&mutex_);
        while (count_ == 0) pthread_cond_wait(&cond_, &mutex_);
        count_--;
        pthread_mutex_unlock(&mutex_);
    }
    void release() {
        pthread_mutex_lock(&mutex_);
        count_++;
        pthread_cond_signal(&cond_);
        pthread_mutex_unlock(&mutex_);
    }
};

enum SyncMode { NO_SYNC = 0, EVENT_SYNC = 1, CRITICAL_SECTION_SYNC = 2 };

// Глобальні об'єкти синхронізації
pthread_mutex_t gCriticalSection = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t gConsoleMutex = PTHREAD_MUTEX_INITIALIZER;
AutoResetEvent gEvent(false);

// Параметри, що передаються у кожен потік
struct ThreadArgs {
    int threadId;
    int pairId;
    int sign;
    int priorityValue;
    const char* priorityName;
    SyncMode mode;
    CountingSemaphore* startSem;
    char* mappedBase;
    size_t mappedOffset;
};

// Потокобезпечний вивід у консоль
void safePrint(const string& text) {
    pthread_mutex_lock(&gConsoleMutex);
    cout << text << flush;
    pthread_mutex_unlock(&gConsoleMutex);
}

// Зміна пріоритету потоку через планувальник ОС
void applyThreadPriority(ThreadArgs* args) {
    pthread_t self = pthread_self();
    int currentPolicy;
    sched_param currentParam{};
    pthread_getschedparam(self, &currentPolicy, &currentParam);
    
    sched_param newParam = currentParam;
    newParam.sched_priority = args->priorityValue;
    pthread_setschedparam(self, currentPolicy, &newParam);
}

// Генерація чисел, вивід на екран та запис у mmap-буфер
void printNumbers(ThreadArgs* args) {
    const int BUFFER_SIZE = 8192;
    char buffer[BUFFER_SIZE];
    
    // Заповнення пробілами для уникнення null-символів у файлі
    memset(buffer, ' ', sizeof(buffer));

    int pos = snprintf(buffer, BUFFER_SIZE,
                       "Пара %d, потік %d, пріоритет: %s\n",
                       args->pairId + 1, args->threadId, args->priorityName);

    safePrint("\nПотік " + to_string(args->threadId) + " (Пара " + to_string(args->pairId + 1) + ") почав вивід...\n");

    bool blockOutput = (args->mode != NO_SYNC);
    if (blockOutput) pthread_mutex_lock(&gConsoleMutex);

    for (int i = 1; i <= 500; i++) {
        int value = (args->sign > 0) ? i : -i;
        
        if (!blockOutput) pthread_mutex_lock(&gConsoleMutex);
        cout << value << " " << flush;
        if (!blockOutput) pthread_mutex_unlock(&gConsoleMutex);
        
        pos += snprintf(buffer + pos, BUFFER_SIZE - pos, "%d ", value);
        usleep(500);
    }

    if (blockOutput) {
        cout << "\n" << flush;
        pthread_mutex_unlock(&gConsoleMutex);
    }
    
    // Копіювання локального буфера напряму у спроєктовану пам'ять файлу
    memcpy(args->mappedBase + args->mappedOffset, buffer, BUFFER_SIZE);
}

void* threadFunction(void* param) {
    ThreadArgs* args = static_cast<ThreadArgs*>(param);
    
    // Очікування дозволу на старт від головного потоку
    args->startSem->acquire();
    applyThreadPriority(args);

    // Вибір логіки роботи залежно від режиму синхронізації
    switch (args->mode) {
        case NO_SYNC:
            printNumbers(args);
            break;
            
        case EVENT_SYNC:
            if (args->sign < 0) {
                gEvent.wait(); // Чекаємо сигнал від іншого потоку
                printNumbers(args);
            } else {
                printNumbers(args);
                gEvent.set(); // Подаємо сигнал про завершення
            }
            break;
            
        case CRITICAL_SECTION_SYNC:
            pthread_mutex_lock(&gCriticalSection);
            printNumbers(args);
            pthread_mutex_unlock(&gCriticalSection);
            break;
    }
    return nullptr;
}

int main() {
    const int THREAD_COUNT = 6;
    const int PAIR_COUNT = 3;
    const size_t SEGMENT_SIZE = 8192;
    const size_t FILE_SIZE = THREAD_COUNT * SEGMENT_SIZE;
    
    // Динамічне формування шляху до Робочого столу
    const char* user = getenv("USER");
    string path = (user != nullptr) ? "/Users/" + string(user) + "/Desktop/lab2_output.txt" : "lab2_output.txt";
    const char* fileName = path.c_str();

    // Відкриття файлу та встановлення його розміру
    int fd = open(fileName, O_CREAT | O_RDWR | O_TRUNC, 0666);
    if (fd == -1) {
        perror("Помилка відкриття файлу");
        return 1;
    }
    ftruncate(fd, FILE_SIZE);
    
    // Мапінг файлу в пам'ять (mmap) для прямого доступу
    void* mapped = mmap(nullptr, FILE_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (mapped == MAP_FAILED) {
        perror("Помилка mmap");
        close(fd);
        return 1;
    }
    memset(mapped, ' ', FILE_SIZE);
    
    // Семафори для синхронного старту кожної пари
    CountingSemaphore pairSemaphores[PAIR_COUNT] = {
        CountingSemaphore(0), CountingSemaphore(0), CountingSemaphore(0)
    };
    
    pthread_t threads[THREAD_COUNT];
    ThreadArgs args[THREAD_COUNT];
    
    SyncMode modes[PAIR_COUNT] = { NO_SYNC, EVENT_SYNC, CRITICAL_SECTION_SYNC };
    int priorityValues[THREAD_COUNT] = { 10, 30, 20, 40, 15, 50 };
    const char* priorityNames[THREAD_COUNT] = { "низький", "високий", "середній", "високий", "низький", "середній" };

    safePrint("Створення потоків у стані очікування...\n");

    // Ініціалізація та запуск потоків (вони одразу блокуються на семафорах)
    for (int pair = 0; pair < PAIR_COUNT; pair++) {
        for (int j = 0; j < 2; j++) {
            int index = pair * 2 + j;
            args[index].threadId = index;
            args[index].pairId = pair;
            args[index].sign = (j == 0) ? 1 : -1;
            args[index].priorityValue = priorityValues[index];
            args[index].priorityName = priorityNames[index];
            args[index].mode = modes[pair];
            args[index].startSem = &pairSemaphores[pair];
            args[index].mappedBase = static_cast<char*>(mapped);
            args[index].mappedOffset = index * SEGMENT_SIZE;
            
            pthread_create(&threads[index], nullptr, threadFunction, &args[index]);
        }
    }

    // Почерговий запуск пар потоків
    for (int pair = 0; pair < PAIR_COUNT; pair++) {
        safePrint("\n-------------------------------------------");
        safePrint("\nЗапуск пари потоків №" + to_string(pair + 1) + "...\n");
        
        // Розблокування двох потоків поточної пари
        pairSemaphores[pair].release();
        pairSemaphores[pair].release();
        
        // Очікування завершення поточної пари перед запуском наступної
        pthread_join(threads[pair * 2], nullptr);
        pthread_join(threads[pair * 2 + 1], nullptr);
    }

    // Примусове скидання змін з пам'яті на диск та очищення ресурсів
    msync(mapped, FILE_SIZE, MS_SYNC);
    munmap(mapped, FILE_SIZE);
    close(fd);

    safePrint("\n\nГОТОВО! Перевір Робочий стіл: lab2_output.txt\n");

    pthread_mutex_destroy(&gCriticalSection);
    pthread_mutex_destroy(&gConsoleMutex);

    return 0;
}

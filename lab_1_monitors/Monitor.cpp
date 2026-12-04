
#include "Monitor.h"
#include <iostream>

Monitor::Monitor()
    : data(nullptr),
      ready(false),
      claimed(false),
      stopping(false)
{
    pthread_mutex_init(&mutex, nullptr);
    pthread_cond_init(&can_produce, nullptr);
    pthread_cond_init(&can_consume, nullptr);
}

Monitor::~Monitor()
{
    pthread_cond_destroy(&can_consume);
    pthread_cond_destroy(&can_produce);
    pthread_mutex_destroy(&mutex);
}

bool Monitor::provide(void* event)
{
    pthread_mutex_lock(&mutex);

    while (ready && !stopping) {
        pthread_cond_wait(&can_produce, &mutex);
    }

    if (stopping) {
        pthread_mutex_unlock(&mutex);
        return false;
    }

    data = event;
    ready = true;
    claimed = false;

    std::cout << "[PRODUCER] Event sent" << std::endl;

    pthread_cond_signal(&can_consume);

    pthread_mutex_unlock(&mutex);

    return true;
}

void* Monitor::consume()
{
    pthread_mutex_lock(&mutex);

    while ((!ready || claimed) && !stopping) {
        pthread_cond_wait(&can_consume, &mutex);
    }

    if (!ready && stopping) {
        pthread_mutex_unlock(&mutex);
        return nullptr;
    }

    claimed = true;

    void* event = data;

    std::cout << "[CONSUMER] Event received" << std::endl;

    pthread_mutex_unlock(&mutex);

    return event;
}

void Monitor::acknowledge()
{
    pthread_mutex_lock(&mutex);

    data = nullptr;
    ready = false;
    claimed = false;

    pthread_cond_signal(&can_produce);

    pthread_mutex_unlock(&mutex);
}

void Monitor::shutdown()
{
    pthread_mutex_lock(&mutex);

    stopping = true;

    pthread_cond_broadcast(&can_consume);
    pthread_cond_broadcast(&can_produce);

    pthread_mutex_unlock(&mutex);
}


#include <iostream>
#include <pthread.h>
#include <unistd.h>
#include <string>

#include "Monitor.h"

struct Event {
    int id;
    std::string message;

    Event(int id, const std::string& message)
        : id(id), message(message) {}
};

struct ThreadArgs {
    Monitor* monitor;
    int event_count;
};

void* producer(void* arg)
{
    auto* args = static_cast<ThreadArgs*>(arg);

    for (int i = 1; i <= args->event_count; ++i) {
        sleep(1);

        Event* event = new Event(
            i,
            "Hello from producer"
        );

        if (!args->monitor->provide(event)) {
            delete event;
            break;
        }
    }

    args->monitor->shutdown();

    return nullptr;
}

void* consumer(void* arg)
{
    auto* args = static_cast<ThreadArgs*>(arg);

    while (true) {
        Event* event = static_cast<Event*>(
            args->monitor->consume()
        );

        if (event == nullptr) {
            break;
        }

        std::cout
            << "[CONSUMER] Processing event #"
            << event->id
            << ": "
            << event->message
            << std::endl;

        delete event;

        args->monitor->acknowledge();
    }

    return nullptr;
}

int main()
{
    Monitor monitor;

    ThreadArgs args {
        &monitor,
        5
    };

    pthread_t producer_thread;
    pthread_t consumer_thread;

    pthread_create(
        &consumer_thread,
        nullptr,
        consumer,
        &args
    );

    pthread_create(
        &producer_thread,
        nullptr,
        producer,
        &args
    );

    pthread_join(producer_thread, nullptr);
    pthread_join(consumer_thread, nullptr);

    std::cout << "\nProgram finished." << std::endl;

    return 0;
}

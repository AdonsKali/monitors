
#ifndef MONITOR_H
#define MONITOR_H

#include <pthread.h>

class Monitor {
private:
    pthread_mutex_t mutex;

    pthread_cond_t can_produce;
    pthread_cond_t can_consume;

    void* data;

    bool ready;
    bool claimed;
    bool stopping;

public:
    Monitor();
    ~Monitor();

    Monitor(const Monitor&) = delete;
    Monitor& operator=(const Monitor&) = delete;

    bool provide(void* event);
    void* consume();
    void acknowledge();
    void shutdown();
};

#endif

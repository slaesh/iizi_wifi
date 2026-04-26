# iizi_wifi

easy wifi.. focus on your projects!


# fixes

.pio/libdeps/esp32dev/AsyncTCP/src/AsyncTCP.cpp:79:8: error: 'xQueueHandle' does not name a type; did you mean 'QueueHandle_t'?
   79 | static xQueueHandle _async_queue;
=> rename xQueueHandle to QueueHandle_t



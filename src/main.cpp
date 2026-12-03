// Deeptime Cosmos - a time-travelling universe simulator.
#include "app.h"

int main(int argc, char** argv) {
    App app;
    if (!app.init(argc, argv)) return 1;
    app.run();
    return 0;
}

// Kills the network side of the chat, for test/chat.py: the newest task called
// chattest (the other one is its window).

#include <unholy.h>

int main(int argc, char** argv) {
    TaskInfo t;
    long newest = 0;
    (void)argc;
    (void)argv;
    for (unsigned int i = 0; schedulerAt(i, &t); i++) {
        const char* name = "chattest";
        int k = 0;
        while (name[k] && t.name[k] == name[k]) k++;
        if (!name[k] && (long)t.id > newest) newest = t.id;
    }
    return newest ? kill(newest) : 1;
}

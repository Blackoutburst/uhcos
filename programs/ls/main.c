#include <unholy.h>
#include <ustd.h>

#define C_RED    "c[255000000;"
#define C_ORANGE "c[255165000;"
#define C_YELLOW "c[200200000;"
#define C_R      "c[255255255;"

static char line[512];
static unsigned long length;

static void add(const char* str) {
    while (*str && length + 1 < sizeof(line)) line[length++] = *str++;
    line[length] = 0;
}

int main(int argc, char** argv) {
    const char* path = argc > 1 ? argv[1] : ".";
    DirEntry e;
    int r;
    unsigned int i = 0;

    for (; (r = readDir(path, i, &e)) > 0; i++) {
        length = 0;
        if (e.isDir) {
            add(C_ORANGE);
            add(e.name);
            add("/");
            print(line);
        } else {
            char buff[22];
            add(C_YELLOW);
            add(e.name);
            add(C_R);
            add(" ");
            c_utoa(buff, e.size);
            add(buff);
            print(line);
        }
    } 
    if (i == 0) print("");

    if (r < 0) {
        length = 0;
        add(C_RED "ls: " C_ORANGE);
        add(r == UNHOLY_ERR_NOT_FOUND ? "not found: " : r == UNHOLY_ERR_NOT_DIR ? "not a directory: " : "cannot read: ");
        add(path);
        print(line);
        return 1;
    }
    return 0;
}

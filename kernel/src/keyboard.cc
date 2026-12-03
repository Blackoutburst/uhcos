#ifndef UHC_TOSTRING_DEFINED
#define UHC_TOSTRING_DEFINED
template<typename T> inline const char* uhc_tostring(const T&) { return "[object]"; }
#endif
#line 1 "src/keyboard.uhc"
#include <keyboard.hh>

namespace Keyboard {
    static const unsigned char keymap[128] = {
        0,    '\'',   '1',  '2',  '3',  '4',  '5',  '6',  '7',  '8',  '9',  '0',  '-',  '=',  '\b', '\t',
        'q',  'w',  'e',  'r',  't',  'y',  'u',  'i',  'o',  'p',  '[',  ']',  '\n', 0,    'a',  's',
        'd',  'f',  'g',  'h',  'j',  'k',  'l',  ';',  '\'', '`',  0,    '\\', 'z',  'x',  'c',  'v',
        'b',  'n',  'm',  ',',  '.',  '/',  0,    '*',  0,    ' '
    };

    static const unsigned char keymap_shift[128] = {
        0,    '\'',   '!',  '@',  '#',  '$',  '%',  '^',  '&',  '*',  '(',  ')',  '_',  '+',  '\b', '\t',
        'Q',  'W',  'E',  'R',  'T',  'Y',  'U',  'I',  'O',  'P',  '{',  '}',  '\n', 0,    'A',  'S',
        'D',  'F',  'G',  'H',  'J',  'K',  'L',  ':',  '"',  '~',  0,    '|',  'Z',  'X',  'C',  'V',
        'B',  'N',  'M',  '<',  '>',  '?',  0,    '*',  0,    ' '
    };

    static unsigned char shift = 0;
    static unsigned char caps = 0;
    static unsigned char extended = 0;

    static Key::It keys[255] = { { 0 } };

    void __update() {
        for (int i = 0; i < 255; i++) {
            if (keys[i].status == PRESSED) {
                keys[i].status = DOWN;
            };
        };
    };

    
    Key::It __find_key(unsigned char code) {
        for (int i = 0; i < 255; i++) {
            if (keys[i].code == code) {
                return keys[i];
            };
        }; 
        return { 0 }; 
    };

    unsigned char inByte(unsigned short port) {
        unsigned char v;
        asm volatile ("inb %1, %0" : "=a"(v) : "Nd"(port));
        return v;
    };

    unsigned char poll() {
        __update();
    
        if (inByte(0x64) & 1) return inByte(0x60);
        return 0;
    };

    unsigned char getChar(unsigned char code) {
        if (code == 0xE0) { 
            extended = 1;
            return 0; 
        };
        if (extended) { 
            extended = 0; 
            return 0; 
        };

        unsigned char released = code & RELEASE_CODE;
        unsigned char key = code & 0x7F;

        if (key == KEY_LSHIFT || key == KEY_RSHIFT) { 
            shift = !released;
            return 0; 
        };
        
        if (key == KEY_CAPSLOCK && !released) { 
            caps = !caps; 
            return 0; 
        };
        
        if (released) return 0;

        unsigned char c = shift ? keymap_shift[key] : keymap[key];
        if (caps && c >= 'a' && c <= 'z') c -= 32;
        else if (caps && c >= 'A' && c <= 'Z') c += 32;
        
        return c;
    };

    unsigned char isKeyPressed(unsigned char code) {
        Key::It k = __find_key(code);
        return k.status == PRESSED;
    };

    unsigned char isKeyReleased(unsigned char code) {
        Key::It k = __find_key(code);
        return k.status == RELEASED;
    };

    unsigned char isKeyDown(unsigned char code) {
        Key::It k = __find_key(code);
        return k.status == DOWN;
    };
    
};

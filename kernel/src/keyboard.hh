#ifndef UHC_TOSTRING_DEFINED
#define UHC_TOSTRING_DEFINED
template<typename T> inline const char* uhc_tostring(const T&) { return "[object]"; }
#endif
#line 1 "src/keyboard.uhh"
namespace Keyboard {
    #define KEY_ESCAPE        0x01
    #define KEY_1             0x02
    #define KEY_2             0x03
    #define KEY_3             0x04
    #define KEY_4             0x05
    #define KEY_5             0x06
    #define KEY_6             0x07
    #define KEY_7             0x08
    #define KEY_8             0x09
    #define KEY_9             0x0A
    #define KEY_0             0x0B
    #define KEY_DASH          0x0C
    #define KEY_EQUAL         0x0D
    #define KEY_BACKSPACE     0x0E
    #define KEY_TAB           0x0F
    #define KEY_Q             0x10
    #define KEY_W             0x11
    #define KEY_E             0x12
    #define KEY_R             0x13
    #define KEY_T             0x14
    #define KEY_Y             0x15
    #define KEY_U             0x16
    #define KEY_I             0x17
    #define KEY_O             0x18
    #define KEY_P             0x19
    #define KEY_LBRACKET      0x1A
    #define KEY_RBRACKET      0x1B
    #define KEY_ENTER         0x1C
    #define KEY_LCONTROL      0x1D
    #define KEY_A             0x1E
    #define KEY_S             0x1F
    #define KEY_D             0x20
    #define KEY_F             0x21
    #define KEY_G             0x22
    #define KEY_H             0x23
    #define KEY_J             0x24
    #define KEY_K             0x25
    #define KEY_L             0x26
    #define KEY_SEMICOLON     0x27
    #define KEY_QUOTE         0x28
    #define KEY_BACKTICK      0x29
    #define KEY_LSHIFT        0x2A
    #define KEY_BACKSLASH     0x2B
    #define KEY_Z             0x2C
    #define KEY_X             0x2D
    #define KEY_C             0x2E
    #define KEY_V             0x2F
    #define KEY_B             0x30
    #define KEY_N             0x31
    #define KEY_M             0x32
    #define KEY_COMMA         0x33
    #define KEY_PERIOD        0x34
    #define KEY_SLASH         0x35
    #define KEY_RSHIFT        0x36
    #define KEY_KEYPAD_MUL    0x37
    #define KEY_LALT          0x38
    #define KEY_SPACE         0x39
    #define KEY_CAPSLOCK      0x3A
    #define KEY_F1            0x3B
    #define KEY_F2            0x3C
    #define KEY_F3            0x3D
    #define KEY_F4            0x3E
    #define KEY_F5            0x3F
    #define KEY_F6            0x40
    #define KEY_F7            0x41
    #define KEY_F8            0x42
    #define KEY_F9            0x43
    #define KEY_F10           0x44
    #define KEY_NUMLOCK       0x45
    #define KEY_SCROLLLOCK    0x46
    #define KEY_KEYPAD_7      0x47
    #define KEY_KEYPAD_8      0x48
    #define KEY_KEYPAD_9      0x49
    #define KEY_KEYPAD_DASH   0x4A
    #define KEY_KEYPAD_4      0x4B
    #define KEY_KEYPAD_5      0x4C
    #define KEY_KEYPAD_6      0x4D
    #define KEY_KEYPAD_PLUS   0x4E
    #define KEY_KEYPAD_1      0x4F
    #define KEY_KEYPAD_2      0x50
    #define KEY_KEYPAD_3      0x51
    #define KEY_KEYPAD_0      0x52
    #define KEY_KEYPAD_PERIOD 0x53
    #define KEY_F11           0x57
    #define KEY_F12           0x58
    #define KEY_SYSRQ         0x54
    #define KEY_ISO_BACKSLASH 0x56
    #define KEY_KEYPAD_ENTER    (KEY_EXTENDED | 0x1C)
    #define KEY_RCONTROL        (KEY_EXTENDED | 0x1D)
    #define KEY_KEYPAD_SLASH    (KEY_EXTENDED | 0x35)
    #define KEY_PRINTSCREEN     (KEY_EXTENDED | 0x37)
    #define KEY_RALT            (KEY_EXTENDED | 0x38)
    #define KEY_PAUSE           (KEY_EXTENDED | 0x45)
    #define KEY_HOME            (KEY_EXTENDED | 0x47)
    #define KEY_UP              (KEY_EXTENDED | 0x48)
    #define KEY_PAGEUP          (KEY_EXTENDED | 0x49)
    #define KEY_LEFT            (KEY_EXTENDED | 0x4B)
    #define KEY_RIGHT           (KEY_EXTENDED | 0x4D)
    #define KEY_END             (KEY_EXTENDED | 0x4F)
    #define KEY_DOWN            (KEY_EXTENDED | 0x50)
    #define KEY_PAGEDOWN        (KEY_EXTENDED | 0x51)
    #define KEY_INSERT          (KEY_EXTENDED | 0x52)
    #define KEY_DELETE          (KEY_EXTENDED | 0x53)
    #define KEY_LGUI            (KEY_EXTENDED | 0x5B)
    #define KEY_RGUI            (KEY_EXTENDED | 0x5C)
    #define KEY_APPS            (KEY_EXTENDED | 0x5D)
    #define KEY_MM_PREV         (KEY_EXTENDED | 0x10)
    #define KEY_MM_NEXT         (KEY_EXTENDED | 0x19)
    #define KEY_MM_MUTE         (KEY_EXTENDED | 0x20)
    #define KEY_MM_CALCULATOR   (KEY_EXTENDED | 0x21)
    #define KEY_MM_PLAY         (KEY_EXTENDED | 0x22)
    #define KEY_MM_STOP         (KEY_EXTENDED | 0x24)
    #define KEY_MM_VOLDOWN      (KEY_EXTENDED | 0x2E)
    #define KEY_MM_VOLUP        (KEY_EXTENDED | 0x30)
    #define KEY_MM_WWW_HOME     (KEY_EXTENDED | 0x32)
    #define KEY_ACPI_POWER      (KEY_EXTENDED | 0x5E)
    #define KEY_ACPI_SLEEP      (KEY_EXTENDED | 0x5F)
    #define KEY_ACPI_WAKE       (KEY_EXTENDED | 0x63)
    #define KEY_MM_WWW_SEARCH   (KEY_EXTENDED | 0x65)
    #define KEY_MM_WWW_FAV      (KEY_EXTENDED | 0x66)
    #define KEY_MM_WWW_REFRESH  (KEY_EXTENDED | 0x67)
    #define KEY_MM_WWW_STOP     (KEY_EXTENDED | 0x68)
    #define KEY_MM_WWW_FORWARD  (KEY_EXTENDED | 0x69)
    #define KEY_MM_WWW_BACK     (KEY_EXTENDED | 0x6A)
    #define KEY_MM_MY_COMPUTER  (KEY_EXTENDED | 0x6B)
    #define KEY_MM_EMAIL        (KEY_EXTENDED | 0x6C)
    #define KEY_MM_MEDIA_SELECT (KEY_EXTENDED | 0x6D)

    #define KEY_EXTENDED      0x80
    #define RELEASE_CODE      0x80
    #define EXTENDED_PREFIX   0xE0
    #define PAUSE_PREFIX      0xE1
    
    #define RELEASED 0
    #define PRESSED 1
    #define DOWN 2

    namespace Key {
        struct It {
            unsigned char code = 0;
            unsigned char status = 0;
        };
    };

    unsigned char inByte(unsigned short port);
    unsigned char poll();
    unsigned char getChar(unsigned char code);
    unsigned char isKeyPressed(unsigned char code);
    unsigned char isKeyReleased(unsigned char code);
    unsigned char isKeyDown(unsigned char code);

    void __update();
    Key::It __find_key(unsigned char code);
};


#pragma once
typedef enum { InputKeyUp, InputKeyDown, InputKeyLeft, InputKeyRight, InputKeyOk, InputKeyBack } InputKey;
typedef enum { InputTypeShort, InputTypeLong, InputTypeRepeat } InputType;
typedef struct {
    InputKey key;
    InputType type;
} InputEvent;

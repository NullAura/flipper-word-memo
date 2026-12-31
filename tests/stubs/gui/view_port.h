#pragma once
typedef void ViewPort;
#define view_port_alloc() NULL
#define view_port_input_callback_set(port, fn, arg) ((void)(fn))
#define view_port_draw_callback_set(port, fn, arg) ((void)(fn))
#define view_port_update(...) ((void)0)
#define view_port_enabled_set(...) ((void)0)
#define view_port_free(...) ((void)0)

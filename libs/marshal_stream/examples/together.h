/* together.h - what the example's server and client say to each other: see together_server.c */
#include "marshal_stream.h"

#define TOGETHER_SCHEMA 0x54470001u     /* change it with the structs below */
#define TOGETHER_PORT   7788u
#define TOGETHER_HZ     30u
#define PEOPLE_MAX      32u             /* slot 0 is the server itself */
#define STONES_MAX      256u

typedef struct Person { MsF32 x, y; MsU32 is_here; } Person;
typedef struct Stone { MsF32 x, y; } Stone;
typedef struct Frame
{
    MsU32  tick, visits, stone_count;
    Person people[PEOPLE_MAX];
    Stone  stones[STONES_MAX];          /* the oldest gives way to the newest */
} Frame;
typedef struct Input
{
    MsF32 x, y;                         /* 0..1 */
    MsU32 stones;                       /* how many this player has put down: a lost packet loses none */
} Input;

typedef char check_input_fits[sizeof(Input) <= MS_INPUT_MAX ? 1 : -1];

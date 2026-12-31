/*
 * Between NBT.so (flash, small, plugin/nbt/nbt_hmi.c) and core.so (HDD, the skin itself).
 * These calls come on threads of BMW's plugin framework: its Dispatcher has four of them (HmiMain 0x8e576e6 makes it with
 * 4), and none is the thread that paints. Nothing here may touch windows.
 */
#ifndef NBT_CORE_H
#define NBT_CORE_H

#define NBT_CORE_ABI 1u
#define NBT_CORE_QUERY "nbt_core_query"
typedef void (*NbtPostFn)(unsigned ms);                   /* run tick() once in ms; any thread */
typedef struct {
    unsigned abi, struct_size;
    int (*open)(const char *home, NbtPostFn post);        /* 0 = started; it gets ready in the background */
    void (*tick)(void);
    int (*toggle)(void);                                  /* NBT look on / off from the next paint on; returns the new state */
    int (*is_on)(void);
    void (*close)(void);                                  /* the stock HMI is as before; the library must stay loaded */
    const char *(*state)(void);                           /* for the page in Settings; never 0 */
} NbtCoreV1;
typedef const NbtCoreV1 *(*NbtCoreQueryFn)(void);

#endif

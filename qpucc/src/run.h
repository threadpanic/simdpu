/* Runs a list of instructions on a simulated quantum computer. */
#ifndef RUN_H
#define RUN_H

/* What a compiled program and qrun have in common. 0 means: not given. */
typedef struct {
    long times;                 /* -n */
    int lanes;                  /* -simd */
    int int_bits;               /* -int */
    int digits;                 /* -qunsigned */
    int help;                   /* -h */
    int version;                /* -V; whoever has the version prints it */
} Switches;

/* Takes the switches out of the arguments. Returns 0 after printing what is
   wrong with them. After -h or -V nothing else is looked at. */
int read_switches(int *argc, char **argv, Switches *switches);

/* Run the listing 'text'. 'name' is for messages, and 'args' are the values for
   'main'. Without -n it runs once and shows its bits; otherwise it runs that
   many times and counts the different answers. With -h it only shows how to run
   it. Returns 0, or 1 after printing
   what is wrong. */
int run_listing(const char *text, const char *name, const Switches *switches,
                int arg_count, char **args);

#endif

/* Runs a list of instructions on a simulated quantum computer. */
#ifndef RUN_H
#define RUN_H

/* What a compiled program and qrun have in common: the switches -n and -simd.
   Takes them out of the arguments. 'times' and 'lanes' are 0 when they are not
   given. Returns 0 when something is wrong with them. */
int read_switches(int *argc, char **argv, long *times, int *lanes);

/* Run the listing 'text'. 'name' is for messages. With times == 0 it runs once
   and shows its bits; otherwise it runs that many times and counts the
   different answers. With lanes == 0 there is one lane. Returns 0, or 1 after
   printing what is wrong. */
int run_listing(const char *text, const char *name, long times, int lanes);

#endif

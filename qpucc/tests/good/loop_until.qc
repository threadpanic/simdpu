//int: 8
//answers: 1
// Look until it is 1. How often that takes is counted, and is at least one.
void main() {
    int rounds = 0;
    bit found = 0;
    while (!found) {
        found = look(turn(0, 45.0d));
        rounds++;
    }
    putbit(rounds > 0);
}

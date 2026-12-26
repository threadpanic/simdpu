// Guess a number: Grover's search once more, now with a qunsigned.
//
//     ./a.out -int 8 -qunsigned 4 -n 1000 11 3
//
// The first number is the secret, from 0 to 15. The second one is how often to ask.
// Somebody who guesses needs 8 questions on average. This needs 3, and is right 96
// times out of 100. grover.qc explains why that works.

void minus() {
    turn(0, 180.0d);
}

void main(int secret, int questions) {
    qunsigned x = turn(0, 45.0d);           // all numbers at once

    for (int i = 0; i < questions; i++) {
        if (x == secret) { minus(); }       // the question

        turn(x, -45.0d);                    // turn that minus into a bigger chance
        if (x == 0) { minus(); }
        turn(x, 45.0d);
    }
    printf("%d\n", look(x));
}

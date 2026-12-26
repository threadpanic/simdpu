// Shor's algorithm: find two factors of a number, by finding a rhythm.
//
//     ./a.out -int 16 -qunsigned 4 15 7
//
// Multiply by 7 again and again, and keep only the rest after dividing by 15:
//
//     1, 7, 4, 13, 1, 7, 4, 13, 1, ...
//
// It repeats every 4 steps, and whoever knows that can find the factors of 15. For a
// number of hundreds of digits the rhythm is far too long to walk through. So this
// takes all the steps at once.
//
// shor.qc does the same for 15 and 7 only, and with every qbit written out.

// The biggest number that divides both. This is by Euclid, 2300 years old.
int gcd(int a, int b) {
    while (b != 0) {
        int rest = a % b;
        a = b;
        b = rest;
    }
    return a;
}

// a * a * a ..., x times, and of that the rest after dividing by n. The digits of x
// say which of a, a * a, a * a * a * a and so on belong in the answer.
//
// It is written for an int. Give it a qunsigned x and it does this for every x at the
// same time: then nobody looks at the digits, and y becomes a qunsigned too.
int power(int a, int x, int n) {
    int y = 1;
    for (int i = 0; i < width(x); i++) {
        if (any(x && (1 << i))) { y = y * a % n; }
        a = a * a % n;
    }
    return y;
}

// After how many steps does it repeat? This may also give too small a number, when
// you see only a part of the rhythm.
int find_rhythm(int a, int n) {
    qunsigned x = turn(0, 45.0d);       // every number of steps at once
    qunsigned y = power(a, x, n);       // and next to each of them, where it ends

    // Every y comes back in x at equal distances. This turns those distances into
    // peaks: the numbers that fit the rhythm add up, and the others cancel out. The
    // letters stand for quantum Fourier transform.
    qft(x);
    int peak = look(x);

    // Think of a wheel that is divided in as many parts as x has numbers. The peak
    // says how far it goes round in one step. When is it back where it began?
    int wheel = 1 << width(x);
    return wheel / gcd(peak, wheel);
}

void main(int n, int a) {
    if (gcd(a, n) != 1) {
        printf("%d divides both, so you had a factor already\n", gcd(a, n));
        return;
    }
    for (int round = 0; round < 20; round++) {
        int steps = find_rhythm(a, n);

        // Is this the whole rhythm, and can we stop halfway? Say that we are at h
        // there. Then h * h leaves 1, so n divides h * h - 1, and that is
        // (h - 1) * (h + 1). The factors of n are divided over those two.
        if (power(a, steps, n) == 1 && steps % 2 == 0) {
            int h = power(a, steps / 2, n);
            int factor = gcd(h - 1, n);
            if (factor != 1) {
                printf("%d = %d * %d\n", n, factor, n / factor);
                return;
            }
        }
    }
    printf("no luck with %d, try another number\n", a);
}

// This works for numbers like 15, 51, 85 and 255, where the wheel can be divided in
// exactly as many parts as the rhythm has steps. For 21 the rhythm can have 6 steps.
// The peaks are then only close to the right places, and one more old trick is needed,
// continued fractions, to find the 6 in what you see.

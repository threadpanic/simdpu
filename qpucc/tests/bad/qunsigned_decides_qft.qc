//error: this qbit decides the 'if' around it, so it cannot be changed here
void main() { qunsigned x = 3; if (any(x)) { qft(x); } }

//error: 'x' is a qunsigned, and with this new value it would forget what it was. What can be taken back is x + n, x - n, x * a % n and !x
void main() { qunsigned x = 3; x = 4; }

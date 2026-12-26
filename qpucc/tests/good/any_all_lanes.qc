//answers: 11001
//lanes: 70
// More lanes than an instruction has names, and a plain bit.
void main() {
    simd qbit one = 1;
    bit x = look(turn(0, 90.0d));
    putbit(look(all(one)));
    putbit(look(any(one)));
    putbit(any(look(!one)));
    putbit(look(any(!one)));
    putbit(all(x));
}

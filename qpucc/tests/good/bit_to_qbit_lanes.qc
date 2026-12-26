//lanes: 2
//answers: 00_00_00_00 00_00_11_00 01_01_00_00 01_01_11_00 10_10_00_00 10_10_11_00 11_11_00_00 11_11_11_00
// Each lane its own bit, or one bit for all lanes; also in a function in lanes.
qbit same(bit b) { qbit r = b; return r; }
void main() {
    simd qbit q = turn(0, 45.0d);
    simd bit x = look(q);
    simd qbit y = x;
    bit b = look(turn(0, 45.0d));
    simd qbit z = b;
    qbit again = same(b);
    simd qbit w = same(x);
    if (y) { turn(w, 90.0d); }
    putbit(x); putbit(look(y)); putbit(look(z)); putbit(look(w));
}

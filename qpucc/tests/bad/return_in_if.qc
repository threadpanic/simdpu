//error: a qbit decides here, and nobody looked at it. So nobody knows whether this is the end: 'return' has to stand after the 'if'
void main() { qbit a = 0; if (a) { return; } }

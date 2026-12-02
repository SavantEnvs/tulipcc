void process(int *buf, int frames, int osc, int phase_inc_q16, int amp) {
    static int phase[256];
    int i = 0;
    while (i < frames) {
        int p = phase[osc];
        if (p < 100) p = p * 2; else p = p - 3;
        buf[i] = p;
        p = p + phase_inc_q16;
        if (p >= 65536) p = p - 65536;
        phase[osc] = p;
        i = i + 1;
    }
}

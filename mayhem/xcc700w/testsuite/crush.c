void process(int *buf, int frames, int chans) {
    int i = 0;
    while (i < frames * chans) { buf[i] = (buf[i] >> 18) << 18; i = i + 1; }
}

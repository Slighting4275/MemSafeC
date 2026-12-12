int main(int argc, char *argv[]) {
    int index = argc == 2 ? -1 : argc == 3 ? 3 : 0;
    const char *text = argv[index];
    return text[0] == 'A' ? 42 : 17;
}

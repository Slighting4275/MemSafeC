const int m6c_data = 42;

int main(int argc, char **argv) {
    return argc == 2 && argv[1][0] == 'm' ? 42 : 11;
}

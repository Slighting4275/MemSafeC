struct Box { int *p; };

static int *replace(struct Box *box, int *next) {
    box->p = next;
    return box->p;
}

int main(void) {
    int x = 1;
    int y = 2;
    struct Box a = { &x };
    int *p = replace(&a, &y);
    x = 3;
    return *p;
}

// EXPECT: error[SC0029]: 'defined' cannot be used as a macro name
// EXPECT: help: Rename the macro and update its uses.
#define defined 1

int main(void) {
    const unsigned char bytes[3] = {
#embed "../pass/embed_data.bin" limit(defined)
    };
    return bytes[0];
}

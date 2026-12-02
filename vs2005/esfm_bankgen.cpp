// C++98 host tool: embed the repository's ESS banks without external tools.
#include <cstdio>

static bool emit_bank(FILE *output, const char *path, const char *name)
{
    FILE *input = std::fopen(path, "rb");
    if (!input) {
        std::fprintf(stderr, "Cannot open ESS bank: %s\n", path);
        return false;
    }
    if (std::fseek(input, 0, SEEK_END) != 0) {
        std::fclose(input);
        return false;
    }
    const long size = std::ftell(input);
    if (size < 512 || size > 65536 || std::fseek(input, 0, SEEK_SET) != 0) {
        std::fprintf(stderr, "Invalid ESS bank size: %s\n", path);
        std::fclose(input);
        return false;
    }
    std::fprintf(output, "static const uint8_t %s[] = {\n", name);
    long count = 0;
    int byte;
    while ((byte = std::fgetc(input)) != EOF) {
        if (count % 16 == 0) std::fputs("    ", output);
        std::fprintf(output, "0x%02x,", unsigned(byte));
        if (++count % 16 == 0) std::fputc('\n', output);
    }
    const bool ok = count == size && !std::ferror(input) && !std::ferror(output);
    std::fclose(input);
    if (count % 16) std::fputc('\n', output);
    std::fputs("};\n", output);
    return ok;
}

int main(int argc, char **argv)
{
    if (argc != 4) {
        std::fprintf(stderr, "Usage: esfm_bankgen common.bin NT4.bin output.h\n");
        return 1;
    }
    FILE *output = std::fopen(argv[3], "w");
    if (!output) {
        std::fprintf(stderr, "Cannot create bank header: %s\n", argv[3]);
        return 1;
    }
    std::fputs("// Generated from esfm_banks/ by esfm_bankgen. Do not edit.\n", output);
    bool ok = emit_bank(output, argv[1], "esfm_common_bank") &&
              emit_bank(output, argv[2], "esfm_nt4_bank");
    if (std::fclose(output) != 0) ok = false;
    if (!ok) {
        std::remove(argv[3]);
        std::fprintf(stderr, "ESS bank header generation failed.\n");
        return 1;
    }
    return 0;
}

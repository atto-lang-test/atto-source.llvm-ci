// Standalone build-time native source emission. No guest interpreter.
#include <array>
#include <cstdio>
#include <iostream>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
#include <string_view>

struct Step {char op, dst, src;};

static void emit(Step step) {
    const auto [op, i, j] = step;
    if (op == 'w') {
        std::cout << "{uint64_t t=r[" << i << "];r[" << i << "]=r[" << j
                  << "];r[" << j << "]=t;}\n";
    } else {
        const char sign = op == 'a' ? '+' : op == 's' ? '-' : '^';
        std::cout << "r[" << i << "]" << sign << "=r[" << j << "];\n";
    }
}

int main() {
#ifdef _WIN32
    if (_setmode(_fileno(stdin), _O_BINARY)==-1 ||
        _setmode(_fileno(stdout), _O_BINARY)==-1) return 1;
#endif
    std::array<Step,256> program{};
    char header[5];
    if (std::fread(header,1,5,stdin)!=5 || std::string_view(header,5)!="RIR1\n") return 1;
    std::size_t n=0;
    for (;;) {
        char line[4];
        const auto count=std::fread(line,1,4,stdin);
        // A read error after a complete row must never certify a prefix.
        if (std::ferror(stdin)) return 1;
        if (!count && std::feof(stdin)) break;
        if (n==program.size() || count!=4 || line[3]!='\n' ||
            std::string_view("asxw").find(line[0])==std::string_view::npos ||
            line[1]<'0' || line[1]>'3' || line[2]<'0' || line[2]>'3' || line[1]==line[2])
            return 1;
        program[n++]={line[0],line[1],line[2]};
    }
    if (!n) return 1;
    std::cout << "#include <stdint.h>\nvoid forward(uint64_t r[4]){\n";
    for (std::size_t i=0;i<n;i++) emit(program[i]);
    std::cout << "}\nvoid inverse(uint64_t r[4]){\n";
    while (n) {
        Step s=program[--n];
        if (s.op=='a') s.op='s';
        else if (s.op=='s') s.op='a';
        emit(s);
    }
    std::cout << "}\n" << std::flush;
    return std::cout.good() ? 0 : 1;
}

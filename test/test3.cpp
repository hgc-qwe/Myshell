#include <iostream>
#include <unistd.h>
#include <string>
#include <string.h>
#include <vector>
#include <sstream>
#include <stdlib.h>
#include <sys/wait.h>
using namespace std;

int main() {
    string cmd;
    static string prev_dir;
    string current_dir;
    char cwd[1024];
    while (true) {
        if (getcwd(cwd, sizeof(cwd)) != nullptr) {
            current_dir = cwd;
            cout << "\033[1;36m" << "mysh:" << cwd << "$ " << "\033[0m";
        } else {
            cout << "\033[1;36m" << "mysh$ " << "\033[0m";
        }
        cout.flush();

        if (!getline(cin, cmd)) break;
        if (cmd.empty()) continue;
        if (cmd == "exit") break;

        istringstream ist(cmd);
        vector<string> args;
        string str;
        while (ist >> str) {
            args.push_back(str);
        }

        vector<char*> arg;
        for (auto& str : args) {
            arg.push_back(const_cast<char*>(str.c_str()));
        }
        arg.push_back(nullptr);

        if (strcmp(arg[0], "cd") == 0) {
            if (args.size() == 1) {
                const char* home = getenv("HOME");
                if (!home) {
                    cerr << "cd: HOME环境变量未设置" << endl;
                }
                else if (chdir(home) == 0) {
                    prev_dir = current_dir;
                } else {
                    perror("cd");
                }
                continue;
            } else if (args.size() == 2 && strcmp(arg[1], "-") == 0) {
                if (prev_dir.empty()) {
                    cerr << "cd: 没有上一目录" << endl;
                } else if (chdir(prev_dir.c_str()) == 0) {
                    prev_dir = current_dir;
                } else {
                    perror("cd");
                }
                continue;
            } else if (args.size() > 2) {
                cerr << "cd:参数太多" << endl;
                continue;
            } else {
                if (chdir(arg[1]) != 0) perror("cd");
                else prev_dir = current_dir;
                continue;
            }
        }

        pid_t pid = fork();
        if (pid == -1) {
            perror("fork");
            return 1;
        } else if (pid == 0) {
            execvp(arg[0], arg.data());
            perror("execlp");
            _exit(1);
        } else {
            wait(NULL);
        }
    }

    return 0;
}
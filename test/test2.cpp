#include <iostream>
#include <unistd.h>
#include <string>
#include <string.h>
#include <vector>
#include <sstream>
#include <sys/wait.h>
using namespace std;

int main() {
    string cmd;
    while (true) {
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

        if (strcmp(arg[0], "cd") == 0) continue;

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
            cout << "子进程结束" << endl;
        }
    }

    return 0;
}
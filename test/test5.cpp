#include <iostream>
#include <unistd.h>
#include <string>
#include <string.h>
#include <vector>
#include <fcntl.h>
#include <sstream>
#include <stdlib.h>
#include <sys/wait.h>
using namespace std;

string get_prompt(string& current_dir) {
    char cwd[1024];
    string pwd;
    if (getcwd(cwd, sizeof(cwd)) != nullptr) {
        current_dir = cwd;
        pwd = string("\033[1;36m") + "mysh:" + string(cwd) + "$ " + "\033[0m";
    } else {
        pwd = string("\033[1;36m") + "mysh$ " + "\033[0m";
    }
    return pwd;  
}

vector<string> parse_command(const string& cmd) {
    vector<string> args;
    if (cmd.empty()) return args;

    istringstream ist(cmd);
    string str;
    while (ist >> str) {
        args.push_back(str);
    }
    return args;
}

bool handle_cd(const vector<string>& args, string& prev_dir, const string& current_dir) {
    if (args.empty() || args[0] != "cd") return false;

    if (args.size() == 1) {
        const char* home = getenv("HOME");
        if (!home) {
            cerr << "cd: HOME环境变量未设置" << endl;
            return false;
        } else if (chdir(home) == 0) {
            prev_dir = current_dir;
            return true;
        } else {
            perror("cd");
            return false;
        }
    } else if (args.size() == 2 && args[1] == "-") {
        if (prev_dir.empty()) {
            cerr << "cd: 没有上一目录" << endl;
            return false;
        } else if (chdir(prev_dir.c_str()) == 0) {
            prev_dir = current_dir;
            return true;
        } else {
            perror("cd");
            return false;
        }
    } else if (args.size() > 2) {
        cerr << "cd:参数太多" << endl;
        return false;
    } else {
        if (chdir(args[1].c_str()) != 0) {
            perror("cd");
            return false;
        }
        else {
            prev_dir = current_dir;
            return true;
        }
    }
}

pid_t execute_external(const vector<char*>& arg) {
    pid_t pid = fork();
    if (pid == -1) {
        perror("fork");
        return 1;
    } else if (pid == 0) {
        execvp(arg[0], arg.data());
        perror("execvp");
        _exit(1);
    } 
    return pid;
}

vector<string> process_redirects(vector<string>& args, string& in_file, string& out_file, bool& append) {
    in_file = "";
    out_file = "";
    append = false;
    vector<string> cmd_args;

    for (int i = 0; i < args.size(); i++) {
        if (args[i] == ">") {
            if (i + 1 >= args.size()) {
                cerr << "语法错误：> 后面缺少文件名" << endl;
                return {};
            }
            out_file = args[i+1];
            append = false;
            i++;
        } else if (args[i] == ">>") {
            if (i + 1 >= args.size()) {
                cerr << "语法错误：>> 后面缺少文件名" << endl;
                return {};
            }
            out_file = args[i+1];
            append = true;
            i++;
        } else if (args[i] == "<") {
            if (i + 1 >= args.size()) {
                cerr << "语法错误：< 后面缺少文件名" << endl;
                return {};
            } 
            in_file = args[i+1];
            i++;
        } else {
            cmd_args.push_back(args[i]);
        }
    }

    return cmd_args;

}

int main() {
    string cmd;
    string prev_dir;
    string current_dir;
    
    while(true) {
        string pwd = get_prompt(current_dir);
        cout << pwd;

        if (!getline(cin, cmd)) break;
        if (cmd == "exit") break;

        vector<string> args = parse_command(cmd);

        vector<char*> arg;
        for (auto& str : args) {
            arg.push_back(const_cast<char*>(str.c_str()));
        }
        arg.push_back(nullptr);

        if (strcmp(arg[0], "cd") == 0) {
            handle_cd(args, prev_dir, current_dir);
            continue;
        }

        pid_t pid = execute_external(arg);
        if (pid > 0) {
            waitpid(pid, NULL, 0);
        } else {
            cout << "[" << pid << "]" << endl;
        }
    }
}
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

struct ParsedCommand {
    vector<string> cmd_args;
    string in_file;
    string out_file;
    bool append;
};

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

pid_t execute_external(const vector<string>& cmd_args, const string& in_file, const string& out_file, bool append) {
    pid_t pid = fork();
    if (pid == -1) {
        perror("fork");
        return -1;
    } else if (pid == 0) {
        signal(SIGINT, SIG_DFL);

        if (!in_file.empty()) {
            int in_fd = open(in_file.c_str(), O_RDONLY);
            if (in_fd == -1) {
                perror("open input");
                _exit(1);
            }
            dup2(in_fd, STDIN_FILENO);
            close(in_fd);
        }
        if (!out_file.empty()) {
            int flags = O_WRONLY | O_CREAT;
            flags |= append ? O_APPEND : O_TRUNC;
            int out_fd = open(out_file.c_str(), flags, 0644);
            if (out_fd == -1) {
                perror("open output");
                _exit(-1);
            }
            dup2(out_fd, STDOUT_FILENO);
            close(out_fd);
        }

        vector<char*> arg;
        for (const auto& str : cmd_args) {
            arg.push_back(const_cast<char*>(str.c_str()));
        }
        arg.push_back(nullptr);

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

vector<string> split_pipe(const string& cmd) {
    vector<string> commands;
    string segment;
    istringstream iss(cmd);

    while (getline(iss, segment, '|')) {
        size_t start = segment.find_first_not_of(" \t");
        if (start == string::npos) continue;

        size_t end = segment.find_last_not_of(" \t");
        commands.push_back(segment.substr(start, end - start + 1));
    }
    return commands;
}

vector<ParsedCommand> parse_pipeline(const vector<string>& commands) {
    vector<ParsedCommand> res;

    for (string cmd_str : commands) {
        vector<string> args = parse_command(cmd_str);

        string in_file, out_file;
        bool append;
        vector<string> cmd_args = process_redirects(args, in_file, out_file, append);

        res.push_back({cmd_args, in_file, out_file, append});
    }
    return res;
}

void setup_child_pipes(int idx, int total, int pipes[][2]) {
    if (idx > 0) {
        dup2(pipes[idx-1][0], STDIN_FILENO);
    }

    if (idx < total-1) {
        dup2(pipes[idx][1], STDOUT_FILENO);
    }

    for (int i = 0; i < total - 1; i++) {
        close(pipes[i][0]);
        close(pipes[i][1]);
    }
}

void setup_child_redirects(const ParsedCommand& cmd) {
    if (!cmd.in_file.empty()) {
        int in_fd = open(cmd.in_file.c_str(), O_RDONLY);
        if (in_fd != -1) {
            dup2(in_fd, STDIN_FILENO);
            close(in_fd);
        } else {
            perror("open input");
            _exit(1);
        }
    }

    if (!cmd.out_file.empty()) {
        int flags = O_WRONLY | O_CREAT;
        flags |= cmd.append ? O_APPEND : O_TRUNC;
        int out_fd = open(cmd.out_file.c_str(), flags, 0644);
        if (out_fd != -1) {
            dup2(out_fd, STDOUT_FILENO);
            close(out_fd);
        } else {
            perror("open output");
            _exit(1);
        }
    }
}

void execute_child_command(const vector<string>& cmd_args) {
    vector<char*> arg;
    for (const auto& str : cmd_args) {
        arg.push_back(const_cast<char*>(str.c_str()));
    }
    arg.push_back(nullptr);

    execvp(arg[0], arg.data());
    perror("execvp");
}

bool execute_pipeline(const vector<ParsedCommand>& parsed) {
    int n = parsed.size();
    int pipes[n-1][2];

    for (int i = 0; i < n-1; i++) {
        if (pipe(pipes[i]) == -1) {
            perror("pipe");
            return false;
        }
    }

    vector<pid_t> pids;
    for (int i = 0; i < n; i++) {
        pid_t pid = fork();

        if (pid == -1) {
            perror("fork");
            return false;
        } else if (pid == 0) {
            signal(SIGINT, SIG_DFL);

            setup_child_pipes(i, n, pipes);
            setup_child_redirects(parsed[i]);
            execute_child_command(parsed[i].cmd_args);
            _exit(1);
        }
        pids.push_back(pid);
    }

    for (int i = 0; i < n - 1; i++) {
        close(pipes[i][0]);
        close(pipes[i][1]);
    }

    for (pid_t pid : pids) {
        waitpid(pid, NULL, 0);
    }

    return true;
}

bool execute_pipeline_background(const vector<ParsedCommand>& parsed) {
    int n = parsed.size();
    int pipes[n-1][2];

    for (int i = 0; i < n-1; i++) {
        if (pipe(pipes[i]) == -1) {
            perror("pipe");
            return false;
        }
    }

    vector<pid_t> pids;
    for (int i = 0; i < n; i++) {
        pid_t pid = fork();

        if (pid == -1) {
            perror("fork");
            return false;
        } else if (pid == 0) {
            signal(SIGINT, SIG_DFL);

            setup_child_pipes(i, n, pipes);
            setup_child_redirects(parsed[i]);
            execute_child_command(parsed[i].cmd_args);
            _exit(1);
        }
        pids.push_back(pid);
    }

    for (int i = 0; i < n - 1; i++) {
        close(pipes[i][0]);
        close(pipes[i][1]);
    }

    if (!pids.empty()) {
        cout << "[" << pids[0] << "]" << endl;
    }

    return true;
}

int main() {
    signal(SIGCHLD, SIG_IGN);
    signal(SIGINT, SIG_IGN);

    string cmd;
    string prev_dir;
    string current_dir;
    string in_file;
    string out_file;
    bool append;
    vector<string>cmd_args;
    
    while(true) {
        string pwd = get_prompt(current_dir);
        cout << pwd;
        cout.flush();

        if (!getline(cin, cmd)) break;
        if (cmd.empty()) continue;
        if (cmd == "exit") break;

        vector<string> args = parse_command(cmd);
        if (args.empty()) continue;

        bool background = false;
        if (args.back() == "&") {
            background = true;
            args.pop_back();
        }

        if (args.empty()) {
            cerr << "语法错误：& 前面没有命令" << endl;
            continue;
        }

        if (cmd.find('|') != string::npos) {
            vector<string>commands = split_pipe(cmd);
            vector<ParsedCommand> parsed = parse_pipeline(commands);
            if (!parsed.empty()) {
                if (background) {
                    execute_pipeline_background(parsed);
                } else {
                    execute_pipeline(parsed);
                }
            }
            continue;
        }

        if (args[0] == "cd") {
            handle_cd(args, prev_dir, current_dir);
            continue;
        }

        cmd_args = process_redirects(args, in_file, out_file, append);
        if (cmd_args.empty()) {
            if (!in_file.empty() || !out_file.empty()) {
                if (!out_file.empty()) {
                    int flags = O_WRONLY | O_CREAT;
                    flags |= append ? O_APPEND : O_TRUNC;
                    int fd = open(out_file.c_str(), flags, 0644);
                    if (fd != -1) close(fd);
                }
                if (!in_file.empty() && out_file.empty()) {
                    cerr << "语法错误：输入重定向缺少命令" << endl;
                }
            }
            continue;
        }

        pid_t pid = execute_external(cmd_args, in_file, out_file, append);
        if (pid > 0) {
            if (background) {
                cout << "[" << pid << "]" << endl;
            } else {
                waitpid(pid, NULL, 0);
            }
        }
    }
}
#ifndef JSONLITE_H
#define JSONLITE_H

#include <string>
#include <vector>

struct ShellCheckIssue {
    int line = 1;
    int endLine = 1;
    int column = 1;
    int endColumn = 1;
    int code = 0;
    std::string level;
    std::string message;
};

bool parseShellCheckJson1(const std::string& jsonText,
                          std::vector<ShellCheckIssue>& outIssues,
                          std::string& outError);

#endif // JSONLITE_H

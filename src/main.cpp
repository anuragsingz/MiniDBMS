#include "DatabaseManager.h"
#include "QueryProcessor.h"
#include "Types.h"

#include <iostream>
#include <string>

static std::string trim(const std::string& s) {
    size_t start = s.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return "";
    size_t end = s.find_last_not_of(" \t\r\n");
    return s.substr(start, end - start + 1);
}

int main(int argc, char* argv[]) {
    std::string dataDir = (argc > 1) ? argv[1] : "data";

    std::cout << "====================================\n"
              << "       MINI DATABASE SYSTEM\n"
              << "====================================\n"
              << "Data directory: " << dataDir << "\n"
              << "Type HELP; for commands, EXIT; to quit.\n\n";

    try {
        minidb::DatabaseManager dbManager(dataDir);
        minidb::QueryProcessor processor(dbManager);

        std::string buffer;
        std::string line;

        while (true) {
            if (buffer.empty()) {
                std::cout << "MiniDBMS";
                if (dbManager.hasActiveDatabase()) {
                    std::cout << "(" << dbManager.activeDatabaseName() << ")";
                }
                std::cout << "> " << std::flush;
            } else {
                std::cout << "      -> " << std::flush;
            }

            if (!std::getline(std::cin, line)) {
                std::cout << "\n";
                break;
            }

            std::string trimmedLine = trim(line);
            if (buffer.empty() && trimmedLine.empty()) {
                continue;
            }

            // Allow EXIT / QUIT / HELP even without trailing semicolon
            std::string upper = minidb::toUpperAscii(trimmedLine);
            if (buffer.empty() && (upper == "EXIT" || upper == "QUIT" || upper == "HELP")) {
                minidb::ExecutionResult res = processor.executeSQL(upper + ";");
                std::cout << "\n" << res.output << "\n\n";
                if (res.shouldExit) break;
                continue;
            }

            buffer += line + "\n";

            // Execute once buffer ends with a semicolon
            std::string trimmedBuf = trim(buffer);
            if (!trimmedBuf.empty() && trimmedBuf.back() == ';') {
                minidb::ExecutionResult res = processor.executeSQL(trimmedBuf);
                std::cout << "\n" << res.output << "\n\n";
                buffer.clear();
                if (res.shouldExit) break;
            }
        }
    } catch (const std::exception& ex) {
        std::cerr << "Fatal startup error: " << ex.what() << "\n";
        return 1;
    }

    return 0;
}

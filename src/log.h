#pragma once
#include <format>
#include <string>

namespace logger {
void Init(const std::wstring& path);
void Write(const std::string& line);

template <class... Args>
void Info(std::format_string<Args...> fmt, Args&&... args) {
    Write(std::format(fmt, std::forward<Args>(args)...));
}
}  // namespace logger

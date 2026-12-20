#pragma once

#include <initializer_list>
#include <string>
#include <string_view>

namespace Localization
{
    std::wstring Get(std::wstring_view key);
    std::wstring Format(std::wstring_view key, std::initializer_list<std::wstring> args);
}

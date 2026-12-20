#include "pch.h"
#include "Localization.h"

namespace
{
    winrt::Microsoft::Windows::ApplicationModel::Resources::ResourceLoader& Loader()
    {
        static winrt::Microsoft::Windows::ApplicationModel::Resources::ResourceLoader loader;
        return loader;
    }
}

std::wstring Localization::Get(std::wstring_view key)
{
    try
    {
        const winrt::hstring value = Loader().GetString(winrt::hstring{ key });
        return std::wstring{ value.c_str(), value.size() };
    }
    catch (...)
    {
        return std::wstring{ key };
    }
}

std::wstring Localization::Format(std::wstring_view key, std::initializer_list<std::wstring> args)
{
    std::wstring result = Get(key);
    size_t index = 0;
    for (const auto& arg : args)
    {
        const std::wstring token = L"{" + std::to_wstring(index++) + L"}";
        size_t pos = 0;
        while ((pos = result.find(token, pos)) != std::wstring::npos)
        {
            result.replace(pos, token.size(), arg);
            pos += arg.size();
        }
    }
    return result;
}

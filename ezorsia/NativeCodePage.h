#pragma once

// The client stores its text as GBK and reads it with the system code page. This makes
// the process behave as on a Simplified Chinese Windows, whatever the system language is.
namespace NativeCodePage {
    constexpr unsigned CodePage = 936;
    // Call first in DllMain, before any text is converted.
    bool Install();
}

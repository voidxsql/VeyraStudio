#pragma once

#include <QString>

namespace Veyra {

inline constexpr char kApplicationName[] = "Veyra Studio";
inline constexpr char kOrganizationName[] = "Veyra";
inline constexpr char kOrganizationDomain[] = "veyra.studio";
inline constexpr char kApplicationId[] = "com.veyra.Studio";
inline constexpr char kApplicationVersion[] = "0.1.0";
inline constexpr char kProjectFormat[] = "veyra-project";
inline constexpr int kProjectFormatVersion = 3;
inline constexpr int kMinSupportedProjectFormatVersion = 1;
inline constexpr int kTimelineFormatVersion = 3;
inline constexpr char kProjectFileExtension[] = "veyra";
inline constexpr qint64 kMaxProjectFileBytes = 64 * 1024 * 1024;

inline QString applicationVersion()
{
    return QString::fromLatin1(kApplicationVersion);
}

} // namespace Veyra

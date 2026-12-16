#ifndef PAGEBUILDER_H
#define PAGEBUILDER_H

#include "settings.h"
#include "textparser.h"

namespace PageBuilder {

// Sets a property of the top-level rule with exactly this selector. A missing
// property or rule is added.
QString setCssProperty(const QString &css, const QString &selector,
                       const QString &property, const QString &value);

QString applyProfile(const QString &css, const Profile &profile);

// Fills %HEADER%, %CSS% and %CONTENT% of the container template.
QString buildPage(const QString &container, const QString &css, const ParsedText &text);

} // namespace PageBuilder

#endif // PAGEBUILDER_H

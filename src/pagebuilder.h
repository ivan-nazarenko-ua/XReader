#ifndef PAGEBUILDER_H
#define PAGEBUILDER_H

#include "settings.h"
#include "textparser.h"

namespace PageBuilder {

// Sets a property of the top-level rule with exactly this selector. A missing
// property or rule is added.
QString setCssProperty(const QString &css, const QString &selector,
                       const QString &property, const QString &value);

// Removes all declarations of a property from the top-level rules with exactly
// this selector.
QString removeCssProperty(const QString &css, const QString &selector, const QString &property);

// Changes only the color of a border declared as "width style color". Any other
// value, such as "none", and a missing property are left as they are.
QString setCssBorderColor(const QString &css, const QString &selector,
                          const QString &property, const QString &color);

// The value that wins in the cascade, empty if there is none.
QString cssProperty(const QString &css, const QString &selector, const QString &property);

// The colors and font sizes set in the CSS. What is missing there or cannot be
// shown in the settings window is taken from Profile().
Profile defaultProfile(const QString &css);

// The same for styles.css in the folder or, if it cannot be read, the built-in one.
Profile loadDefaultProfile(const QString &appDir);

QString applyProfile(const QString &css, const Profile &profile);

// Fills %HEADER%, %CSS% and %CONTENT% of the container template.
QString buildPage(const QString &container, const QString &css, const ParsedText &text);

} // namespace PageBuilder

#endif // PAGEBUILDER_H

/********************************************\
**     ____  _____ __
**    / __ \/ ___// /
**   / /_/ /\__ \/ /
**  / ____/___/ / /___
** /_/    /____/_____/
**
** Open-Source Programming Language
** License: MIT
** Maintained by Baseplate2000
**
** Description: PSL template class
**
\********************************************/

#include "psl/template.hpp"
#include "psl/diagnostics.hpp"

namespace psl {

    std::vector<TemplateSegment> split_template(std::string_view source) {
        constexpr std::string_view open = "<%psl";
        constexpr std::string_view close = "%>";

        std::vector<TemplateSegment> parts;
        std::size_t cursor = 0;
        std::size_t first = source.find(open);

        if (first == std::string_view::npos) {
            parts.push_back({true, std::string(source)});
            return parts;
        }

        while (cursor < source.size()) {
            const std::size_t start = source.find(open, cursor);
            if (start == std::string_view::npos) {
                if (cursor < source.size()) parts.push_back({false, std::string(source.substr(cursor))});
                break;
            }

            if (start > cursor) parts.push_back({false, std::string(source.substr(cursor, start - cursor))});

            const std::size_t body_start = start + open.size();
            const std::size_t end = source.find(close, body_start);
            if (end == std::string_view::npos) {
                throw PslError("Unclosed <%psl template block", {start, 1, start + 1});
            }

            parts.push_back({true, std::string(source.substr(body_start, end - body_start))});
            cursor = end + close.size();
        }

        return parts;
    }

    bool is_template_source(std::string_view source) {
        return source.find("<%psl") != std::string_view::npos;
    }

} // namespace psl

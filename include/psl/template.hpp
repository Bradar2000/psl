#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace psl {
    struct TemplateSegment {
        bool code{false};
        std::string content;
    };

    std::vector<TemplateSegment> split_template(std::string_view source);
    bool is_template_source(std::string_view source);
} // namespace psl

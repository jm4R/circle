#pragma once

#include "workbench.hpp"

#include <string>
#include <vector>

struct gallery_page
{
    std::string category;
    // The name of the class, which is also the address of the page.
    std::string name;
    std::string summary;
    // More words that the search finds.
    std::string keywords;
    void (*build)(workbench&);
};

// Sorted by category.
const std::vector<gallery_page>& gallery_pages();

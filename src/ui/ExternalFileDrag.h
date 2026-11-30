#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/** Dragging files out of the editor into a DAW, a sampler or a file manager (header-only). */
namespace ExternalFileDrag
{
    /** Starts the OS drag of `files` from `source`. Call it from mouseDrag, while the pointer is
        still over `source` (JUCE's documented requirement). JUCE's X11 drag source writes
        "file://" + path without percent-encoding, so it gets encoded URIs on Linux; other
        platforms want plain paths. */
    inline void start (juce::Component& source, const juce::Array<juce::File>& files)
    {
        juce::StringArray items;
        for (const auto& file : files)
        {
           #if JUCE_LINUX || JUCE_BSD
            items.add (juce::URL (file).toString (false));
           #else
            items.add (file.getFullPathName());
           #endif
        }
        juce::DragAndDropContainer::performExternalDragDropOfFiles (items, false, &source);
    }
}

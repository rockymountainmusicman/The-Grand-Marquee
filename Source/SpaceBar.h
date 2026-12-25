#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// The space bar in our own window: it reaches the player whatever page is showing and whatever was clicked last, unless something is being typed.
// The same file in all our keyboards. Inside a DAW the space bar belongs to the DAW, and this stays out of it.
class SpaceBar final : public juce::KeyListener
{
public:
    ~SpaceBar() override { watch (nullptr); }
    std::function<bool()> onPress;
    void watch (juce::Component* window)
    {
        if (window == watched.getComponent()) return;
        if (watched != nullptr) watched->removeKeyListener (this);
        watched = window; if (window != nullptr) window->addKeyListener (this);
    }
    bool keyPressed (const juce::KeyPress& k, juce::Component*) override
    {
        if (watched == nullptr || k != juce::KeyPress (juce::KeyPress::spaceKey)) return false;
        const auto now = juce::Time::getMillisecondCounter(); const bool again = held && now - last < 1100; held = true; last = now;       // a key held down repeats itself, but counts once
        return again || (onPress && onPress());
    }
    bool keyStateChanged (bool, juce::Component*) override { if (! juce::KeyPress::isKeyCurrentlyDown (juce::KeyPress::spaceKey)) held = false; return false; }

private:
    juce::Component::SafePointer<juce::Component> watched; bool held = false; juce::uint32 last = 0;
};

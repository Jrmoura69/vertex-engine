#include "VxNotifications.h"

#include <algorithm>

namespace VertexEditor
{
    float VxNotification::Opacity() const
    {
        const float in = std::clamp(age / 0.2f, 0.0f, 1.0f);
        const float out = std::clamp(Remaining() / 0.4f, 0.0f, 1.0f);
        return std::min(in, out);
    }

    void VxNotificationQueue::Push(const std::string& text, VxNotifyKind kind, float seconds)
    {
        if (!items.empty() && items.back().text == text && items.back().kind == kind && items.back().Remaining() > 0.0f)
        {
            items.back().count += 1;
            items.back().age = std::min(items.back().age, 0.2f);   // fica mais um pouco
            items.back().duration = std::max(items.back().duration, seconds);
            return;
        }

        VxNotification item;
        item.text = text;
        item.kind = kind;
        item.duration = std::max(seconds, 0.5f);
        items.push_back(item);

        while (items.size() > MaxVisible)
        {
            items.erase(items.begin());
        }
    }

    void VxNotificationQueue::Update(float deltaTime)
    {
        for (VxNotification& item : items)
        {
            item.age += std::max(deltaTime, 0.0f);
        }

        items.erase(std::remove_if(items.begin(), items.end(), [](const VxNotification& n) { return n.Remaining() <= 0.0f; }), items.end());
    }
}

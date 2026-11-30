#include "TouchGestures.h"

#include <algorithm>
#include <cmath>

namespace VertexEditor
{
    void TouchGestures::Centroid(float& x, float& y, float& outSpread) const
    {
        x = y = outSpread = 0.0f;
        if (fingers.empty()) return;

        for (const Finger& f : fingers)
        {
            x += f.x;
            y += f.y;
        }
        x /= static_cast<float>(fingers.size());
        y /= static_cast<float>(fingers.size());

        // Distancia media ate o meio (com 2 dedos: metade da distancia entre eles).
        for (const Finger& f : fingers)
        {
            outSpread += std::sqrt((f.x - x) * (f.x - x) + (f.y - y) * (f.y - y));
        }
        outSpread = outSpread * 2.0f / static_cast<float>(fingers.size());
    }

    void TouchGestures::Down(std::uint64_t id, float x, float y, double time)
    {
        if (fingers.empty())
        {
            // Novo gesto.
            downTime = time;
            pending.startX = x;
            pending.startY = y;
            pending.moved = false;
            pending.multi = false;
            pending.held = false;
            longPressSent = false;
            lastX = x;
            lastY = y;
        }

        auto found = std::find_if(fingers.begin(), fingers.end(), [id](const Finger& f) { return f.id == id; });
        if (found != fingers.end())
        {
            found->x = x;
            found->y = y;
        }
        else
        {
            fingers.push_back({ id, x, y });
        }

        if (fingers.size() >= 2)
        {
            pending.multi = true;
            Centroid(centerX, centerY, spread);
        }
    }

    void TouchGestures::Move(std::uint64_t id, float x, float y)
    {
        auto found = std::find_if(fingers.begin(), fingers.end(), [id](const Finger& f) { return f.id == id; });
        if (found == fingers.end()) return;

        found->x = x;
        found->y = y;

        if (fingers.size() >= 2)
        {
            float cx = 0.0f, cy = 0.0f, s = 0.0f;
            Centroid(cx, cy, s);
            pending.panX += cx - centerX;
            pending.panY += cy - centerY;
            pending.pinch += s - spread;
            centerX = cx;
            centerY = cy;
            spread = s;
            return;
        }

        if (pending.multi) return;   // sobrou 1 dedo de um gesto de 2: nao vira giro

        if (!pending.moved)
        {
            const float dx = x - pending.startX;
            const float dy = y - pending.startY;
            if (dx * dx + dy * dy <= slop * slop) return;
            pending.moved = true;
            lastX = x;      // o giro comeca daqui (a folga nao conta)
            lastY = y;
            return;
        }

        pending.dragX += x - lastX;
        pending.dragY += y - lastY;
        lastX = x;
        lastY = y;
    }

    void TouchGestures::Up(std::uint64_t id, float x, float y, double time)
    {
        auto found = std::find_if(fingers.begin(), fingers.end(), [id](const Finger& f) { return f.id == id; });
        if (found == fingers.end()) return;

        fingers.erase(found);

        if (!fingers.empty())
        {
            // Saiu um dedo de varios: o meio muda de lugar sem ser "arrastar".
            Centroid(centerX, centerY, spread);
            return;
        }

        const bool quick = (time - downTime) <= tapTime;

        if (!pending.multi && !pending.moved && !longPressSent && quick)
        {
            pending.x = x;
            pending.y = y;

            const float dx = x - lastTapX;
            const float dy = y - lastTapY;

            if (time - lastTapTime <= doubleTapTime && dx * dx + dy * dy <= doubleTapDistance * doubleTapDistance)
            {
                pending.doubleTap = true;
                lastTapTime = -10.0;
            }
            else
            {
                pending.tap = true;
                lastTapTime = time;
                lastTapX = x;
                lastTapY = y;
            }
        }
    }

    void TouchGestures::Cancel()
    {
        fingers.clear();
        pending = Frame();
        longPressSent = false;
    }

    void TouchGestures::Update(double time)
    {
        if (fingers.size() == 1 && !pending.multi && !pending.moved && !longPressSent && time - downTime >= longPressTime)
        {
            longPressSent = true;
            pending.longPress = true;
            pending.held = true;
            pending.x = fingers[0].x;
            pending.y = fingers[0].y;
        }
    }

    TouchGestures::Frame TouchGestures::Take()
    {
        Frame frame = pending;
        frame.fingers = static_cast<int>(fingers.size());

        if (!frame.tap && !frame.doubleTap && !frame.longPress && !fingers.empty())
        {
            frame.x = fingers[0].x;
            frame.y = fingers[0].y;
        }

        // Zera o que e "deste quadro"; o estado do gesto continua.
        pending.dragX = pending.dragY = 0.0f;
        pending.panX = pending.panY = 0.0f;
        pending.pinch = 0.0f;
        pending.tap = pending.doubleTap = pending.longPress = false;
        return frame;
    }
}

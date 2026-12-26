# Ashley's Selection Fix

A Geode mod for the Geometry Dash 2.2091 editor. Selection follows what you see, not the game's selection boxes.

## The bug

The game builds an unskewed box from an object's size, scale and X rotation. Warped objects (different X and Y rotation) get a box that does not match their picture. When several boxes contain the click, the game ignores which object is in front.

## What the mod does

- A click tests the actual pixels of every object's sprites, with their real skew. The frontmost hit wins.
- Clicking the same spot again goes one visible object further back.
- If no pixel is hit, objects within 3 screen pixels count, then the empty middle of objects, smallest first. The middle ends at the outline of the picture.
- Swipe selects objects whose visible pixels touch the box.
- Clicks in delete mode follow the same rules.

Glow and particles do not count as part of an object.

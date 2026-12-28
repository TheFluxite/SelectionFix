# Ashley's Selection Fix

A Geode mod for the Geometry Dash 2.2091 editor. Warped objects are selected by what you see, not by the game's selection boxes.

## The bug

The game builds an unskewed box from an object's size, scale and X rotation. Warped objects (different X and Y rotation) get a box that does not match their picture. When several boxes contain the click, the game ignores which object is in front.

## What the mod does

- Only warped objects are fixed. Where no warped object is under the cursor, the game selects exactly as it does without the mod.
- A click tests the actual pixels of warped objects, with their real skew. If one is hit, the frontmost visible object at that spot wins.
- Clicking the same spot again goes one visible object further back, then to the other objects there, then to hidden warped ones.
- Warped objects that are faded out, hidden or toggled off can still be selected by their picture.
- If nothing else is hit, warped objects within 3 screen pixels count, then their empty middle, smallest first. The middle ends at the outline of the picture.
- Swipe selects warped objects whose picture touches the box.
- Clicks in delete mode follow the same rules.

Glow and particles do not count as part of an object.

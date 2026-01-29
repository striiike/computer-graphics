# CS-C3100 Computer Graphics, Fall 2025
# Lehtinen / Kemppinen, Kallio, Kautto, Míchal
#
# Assignment 3: Hierarchical transforms and Skinning

Student name:
Student number:
Hours spent on requirements (approx.): 6h
Hours spent on extra credit (approx.): 10h

# First, a 10-second poll about this assignment period:

Did you go to exercise sessions?

Did you work on the assignment using Aalto computers, your own computers, or both?

# Which parts of the assignment did you complete? Mark them 'done'.
# You can also mark non-completed parts as 'attempted' if you spent a fair amount of
# effort on them. If you do, explain the work you did in the problems/bugs section
# and leave your 'attempt' code in place (commented out if necessary) so we can see it.

           R1 Calculating joint positions (1 p): done
                   R2 Rotating the joints (2 p): done
  R3 Visualizing joint coordinate systems (2 p): done
       R4 Skeletal subspace deformation (4 pts): done
                R5 Skinning for normals (1 pts): done

# Did you do any extra credit work?

- R5's extra credit part(1p): done

- SSD on the GPU (2p): done

- IK: done
use `IK Mode` to enable it, click on joint to select it, drag mouse to move the joint, the child joints will follow the movement.
only the chain from root to the selected joint is affected.
use right mouse button to move the desired joint position
I used pseudo-inverse to compute the joint angle updates, i.e. damped least squares method. 
the iterations and damped factor can be adjusted in the UI

- Animation: done
use IK to drag joints and use `Capture Keyframe` to have keyframes, then Animation use lerp to interpolate between keyframes.
use custom animation to play.

# Are there any known problems/bugs remaining in your code?

No

# Did you collaborate with anyone in the class?

I received help from discussion in slack.

# Any other comments you'd like to share about the assignment or the course so far?

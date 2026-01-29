# CS-C3100 Computer Graphics, Fall 2025
# Lehtinen / Kemppinen, Kallio, Kautto, Míchal
#
# Assignment 2: Curves and Surfaces

Student name:
Student number:
Hours spent on requirements (approx.): 7h
Hours spent on extra credit (approx.): 12-15h

# First, some questions about how you worked on this assignment.
# Your answers in this section will be used to improve the course.
# They will not be judged or affect your points, but please answer them.

- Did you go to lectures?

Yes.

- Please list all platforms you used when working on this assignment.
  E.g., Aalto Windows computers, your own Mac or Linux computers, Aalto VDI virtual machines..

My own Windows computer.


# Which parts of the assignment did you complete? Mark them 'done'.
# You can also mark non-completed parts as 'attempted' if you spent a fair amount of
# effort on them. If you do, explain the work you did in the problems/bugs section
# and leave your 'attempt' code in place (commented out if necessary) so we can see it.

                        R1 Evaluating Bezier curves (3p): done
                      R2 Evaluating B-spline curves (1p): done
       R3 Subdividing a mesh into smaller triangles (2p): done
        R4 Computing positions for the new vertices (2p): done
R5 Smoothing the mesh by repositioning old vertices (2p): done

# Did you do any extra credit work?

- Proper handling of boundaries for Loop subdivision (3p): done

Can be verified by loading patch.obj and tested by using verify_requirements.py 6. Only the boundary vertices are calculated using the boundary rules.

- Local coordinate frames on the curve (1 p): done

I followed the instructions in the appendixes, set the arbitrary binormal vector to (0,0,1).
Can be verified by loading norm.json and tested by using verify_requirements.py 7.

- Surfaces of revolution (3 p): done

Results can be checked in state_08.json by pressing F8. It is the wineglass.json profile.

- Generalized cylinders (3 p): done

Results can be checked in state_09.json by pressing F9. It is the `weirder.json`. 
And I have to implement the untwisting part in order to make the surface look correct.
Since the beginning and the end of the curve doesnot always meet, given that the binormal vector is arbitrary.
The untwisting part is implemented in curve.cpp `void untwisting(const vector<CurvePoint>& curve, vector<CurvePoint>& dest)`.

- While subdividing, assign new colors to the vertices based on how old they are to visualize how the
smoothness develops. (1p): done

an optional age-based vertex coloring system for Loop subdivision that can be toggled with the 'A' key or checkbox, 
which assigns different colors (gray→red→orange→yellow→green→blue→purple→magenta)

- Implement another type of spline curve (Catmull-Rom) (3p): done

Implemented with proper basis matrix and integrated into the JSON format.
the matrix is from `https://www.mvps.org/directx/articles/catmull/`.
Can be verified by pressing F10 and load `assets/curves/catmull_rom.json`.

- κ-curves (4p): done

Implementation of κ-curves following Yan et al. algorithm, and use Cardano's algebraic formula to solve the cubic equations.
Can be verified by loading `asset/curves/kappa.json` by pressing F11.

- Implement another kind of primitive curve (Trefoil Knot) (?p): done

I multiplied the number of intervals by 4 to make it smoother for complex shape.
Can be verified by pressing F12 and load `assets/curves/trefoil_cylinder.json`.

control points definition:
P[0] = [scale, 0, 0] - Overall scale factor (required)
P[1] = [p, 0, 0] - Knot parameter p (optional, default: 2.0)
P[2] = [q, 0, 0] - Knot parameter q (optional, default: 3.0)








# Are there any known problems/bugs remaining in your code?

no

# Did you collaborate with anyone in the class?

no

# Any other comments you'd like to share about the assignment or the course so far?

the comments for Surfaces of Revolution is *VERY* misguiding. not only wrong order for different lines, but also not complied with examples in `norm.json`.

    //
    //   4     9     10
    //    3     8     11
    //    2 --> 7 --> 12 ----------[in this direction]--------->
    //    1     6     13 
    //   0     5     14
    //


It would be much better if the arbitrary B0 is fixed for `Local coordinate frames on the curve` as well for REFERENCE. 
Because I found bugs while doing Surfaces of revolution and Generalized cylinders, which turned out to be caused by the curve's bug.
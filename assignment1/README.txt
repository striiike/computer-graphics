# CS-C3100 Computer Graphics, Fall 2025
# Lehtinen / Kemppinen, Kallio, Kautto, Míchal
#
# Assignment 1: Warmup / Introduction

Student name:
Student number:
Hours spent on requirements (approx.): 3h
Hours spent on extra credit (approx.): 6h

# First, some questions about where you come from and how you got started.
# Your answers in this section will be used to improve the course.
# They will not be judged or affect your points, but please answer all of them.
# Keep it short; answering shouldn't take you more t han 5-10 minutes.

- What are you studying here at Aalto? (Department, major, minor...?)

Department: SCI
Major: Computer Science

- Which year of your studies is this?

1st year

- Is this a mandatory course for you?

No

- Have you had something to do with graphics before? Other studies, personal interests, work?

No

- Do you remember basic linear algebra? Matrix and vector multiplication, cross product, that sort of thing?

Yes

- How is your overall programming experience? What language are you most comfortable with?

I have some experience with programming, primarily in Python.

- Do you have some experience with these things? Which versions of them? (If not, do you have experience with something similar such as C or Direct3D?)

C++: Yes
OpenGL: No

- Have you used a version control system such as Git, Mercurial or Subversion? Which ones?

Yes, I have used Git.

- Did you work on the assignment using Aalto computers, your own computers, or both?

own computer

# Which parts of the assignment did you complete? Mark them 'done'.
# You can also mark non-completed parts as 'attempted' if you spent a fair amount of
# effort on them. If you do, explain the work you did in the problems/bugs section
# and leave your 'attempt' code in place (commented out if necessary) so we can see it.

(Try to get everything done! Based on previous data, virtually everyone who put in the work and did well in the first two assignments ended up finishing the course, and also reported a high level of satisfaction at the end of the course.)

                            opened this file (0p): done
                         R1 Moving an object (1p): done
R2 Generating a simple cone mesh and normals (3p): done
  R3 Converting mesh data for OpenGL viewing (3p): done
           R4 Loading a large mesh from file (3p): done

# Did you do any extra credit work?

- Version control (1 p) : done
- Rotate and scale transforms (1 p) : done

Use Q and E to rotate the object, use A and D to scale the object.
Rotation angle is 0.05pi per key press, and scaling factor is 0.03 per key press and minimum scale is 0.1.

- Transforming normals in vertex shader (1 p) : done

I inverse the position matrix and transpose it to fulfill uneven scaling.

- Better camera (up to 3 p) : done

This is done by using spherical coordinates to represent the camera position(virtual trackball).

- Animation (0.5 p) : done

auto rotation 0.05pi per second when 'R' is pressed.

- Viewport and perspective (1p) : done

Sx -> 1 / tan(fov_x/2)
Sy -> 1 / tan(fov_y/2)
Sy = Sx * aspect
I set the default to 90 degree which is the preset in the assignment.
And I change the Sx and Sy as described because that the biggest size for projection space to ndc is n * tan(fov/2), n is the near plane distance.

- Efficiently transforming normals in vertex shader (2 p) : done

I did it in CPU C++ side, and pass it using uniform variable to OpenGL.

- Add support for loading another file format (up to 4 p) : done

I added support for .ply file with format of ascii and binary_little_endian(my device is little-endian).
Additionally test files are included in the folder "./asset/mesh/*_bin.ply" and "./asset/mesh/*_ascii.ply".

- Mesh simplification (? p) : not done
- Rendering Signed Distance Fields (? p) : not done

(Describe what you did and, if there was a substantial amount of work involved, how you did it. Also describe how to use/activate your extra features, if they are interactive.)

# Are there any known problems/bugs remaining in your code?

Not that I know of.

(Please provide a list of the problems. If possible, describe what you think the cause is, how you have attempted to diagnose or fix the problem, and how you would attempt to diagnose or fix it if you had more time or motivation. This is important: we are more likely to assign partial credit if you help us understand what's going on.)

# Did you collaborate with anyone in the class?

No

(Did you help others? Did others help you? Let us know who you talked to, and what sort of help you gave or received.)

# Did you use any AI tools to complete the assignment?

Copilot which is inherently in Visual Studio

(What did you use and how? We're interested in your experiences to get an idea of how to best accommodate for the future.)

# Any other comments you'd like to share about the assignment or the course so far?

(Was the assignment too long? Too hard? Fun or boring? Did you learn something, or was it a total waste of time? Can we do something differently to help you learn? Please be brutally honest; we won't take it personally.)


import os
import subprocess
import importlib.util
import sys
from dataclasses import dataclass
from typing import Optional
import numpy as np          # pip install numpy
from PIL import Image       # pip install pillow
from PIL import ImageFont
from PIL import ImageDraw
import json
import tyro                 # pip install tyro

_temp_file_name = '__verification.png'


font = None


def overlay(im: Image.Image, text: str):
    if font is None:
        return im
    
    draw = ImageDraw.Draw(im)
    draw.text((0, 0), text, (255,255,255), font=font)
    return im


def check_reference(state_json: str, test_exe: str, output_differences: bool) -> bool:
    """Check a single test case against its reference image.
    
    Args:
        state_json: Path to the JSON state file
        test_exe: Path to the test executable
        output_differences: Whether to output difference images
        
    Returns:
        True if test passed, False otherwise
    """
    with open(state_json, 'rt', encoding='UTF-8') as f:
        state = json.load(f)
        print(f'{state_json} ', end='')
        args = [test_exe, '--state', state_json, '--output', _temp_file_name]
        completed = subprocess.run(args, capture_output=True)
        if completed.returncode != 0:
            print(f'Error running reference state "{state_json}", stderr dump below')
            print(completed.stderr)
            return False
        else:
            student_image = Image.open(_temp_file_name).convert('RGB')
            reference_image = Image.open(state["reference_image"]).convert('RGB')
            assert student_image.size == reference_image.size
            
            sinp = np.array(student_image).astype(np.float32)
            refnp = np.array(reference_image).astype(np.float32)
            
            MSE = np.mean((sinp - refnp)**2)
            print(f'MSE={MSE:6.2f} ', end='')

            test_passed = MSE < 1.0
            
            if test_passed:
                print(' PASS', end=' ' if output_differences else '\n')
            else:
                print(' FAIL', end=' ' if output_differences else '\n')
                
            if output_differences:
                difference_image = np.clip(128 + np.array(student_image).astype(np.int32) - np.array(reference_image).astype(np.int32), 0, 255).astype(np.uint8)
                
                w, h = student_image.width, student_image.height
                comp = np.zeros((h, 3*w, 3), dtype=np.uint8)
                comp[:, :w, :] = np.array(overlay(reference_image, 'Reference image'))
                comp[:, w:2*w, :] = np.array(overlay(student_image, 'Test image'))
                comp[:, 2*w:, :] = np.array(overlay(Image.fromarray(difference_image), 'Difference'))
                
                root, _ = os.path.splitext(state_json)
                diff_file = f'{root}_difference.png'
                Image.fromarray(comp).save(diff_file)
                
                print(f' => {diff_file}')
        
            os.remove(_temp_file_name)

            return test_passed


def import_test_cases_from_module(module_path: str) -> list[str]:
    """Import test_cases variable from a Python module.
    
    Args:
        module_path: Path to the Python module (e.g., 'my_tests.py')
        
    Returns:
        List of test case paths
        
    Raises:
        ImportError: If module cannot be loaded
        AttributeError: If module doesn't have test_cases variable
    """
    spec = importlib.util.spec_from_file_location("test_cases_module", module_path)
    if spec is None or spec.loader is None:
        raise ImportError(f"Cannot load module from {module_path}")
    
    module = importlib.util.module_from_spec(spec)
    sys.modules["test_cases_module"] = module
    spec.loader.exec_module(module)
    
    if not hasattr(module, 'test_cases'):
        raise AttributeError(f"Module {module_path} does not define 'test_cases' variable")
    
    return module.test_cases


@dataclass
class Args:
    """Arguments for verify_requirements script."""
    
    test_exe: str
    """Path to the test executable."""
    
    states_to_check: Optional[str] = None
    """Comma-separated list of state numbers (e.g., '1,2,3'). 
    Will be converted to 'saved_states/reference_state_XX.json' paths."""
    
    import_cases_from: Optional[str] = None
    """Path to Python module to import test_cases from. 
    The module should define a 'test_cases' variable containing a list of paths."""
    
    output_differences: bool = True
    """Whether to output difference images for failed tests."""

    font_size: int = 64
    """Size of the font to use for text overlay."""


def verify_requirements(args: Args):
    """Run verification tests against reference images.
    
    Args:
        args: Command line arguments
    """
    global font
    if args.font_size > 0:
        font = ImageFont.truetype("assets/fonts/roboto_mono.ttf", args.font_size)
    else:
        font = None
    
    # Gather test cases from either source
    test_cases: list[str] = []
    
    if args.import_cases_from:
        # Import test cases from specified module
        print(f"Importing test cases from {args.import_cases_from}")
        test_cases = import_test_cases_from_module(args.import_cases_from)
        print(f"Loaded {len(test_cases)} test cases")
    elif args.states_to_check:
        # Construct test case paths from numbered states
        test_cases = [
            f'saved_states/reference_state_{int(s):02d}.json' 
            for s in args.states_to_check.split(',')
        ]
    else:
        raise ValueError("Must specify either --states-to-check or --import-cases-from")
    
    # Run all test cases
    results = []
    for test_case in test_cases:
        passed = check_reference(test_case, args.test_exe, args.output_differences)
        results.append((test_case, passed))
    
    # Print summary
    print("\n" + "="*80)
    print("SUMMARY:")
    passed_count = sum(1 for _, passed in results if passed)
    total_count = len(results)
    print(f"Passed: {passed_count}/{total_count}")
    
    if passed_count < total_count:
        print("\nFailed tests:")
        for test_case, passed in results:
            if not passed:
                print(f"  - {test_case}")
        sys.exit(1)
    else:
        print("All tests passed!")
        sys.exit(0)


if __name__ == '__main__':
    args = tyro.cli(Args)
    verify_requirements(args)
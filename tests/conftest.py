import os
import sys

# RobCo-Core's harness: the --board option, the board fixture, need_mtools
# and robco_build. UOS adds --build-dir for the image under test, and
# --retros-img with --mfboot-sys for the whole-chain tests, and
# --chain-card for the nightly's card.
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CORE = os.path.join(ROOT, "external", "robco-core")
sys.path.insert(0, os.path.join(CORE, "tests"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
pytest_plugins = ["harness.plugin"]

import shutil  # noqa: E402

import pytest  # noqa: E402

# The nightly passes its card through this variable: pytest refuses an
# option it does not know, so the library's workflow cannot pass one.
CHAIN_CARD_VAR = "ROBCO_CHAIN_CARD"


def pytest_addoption(parser):
    parser.addoption("--build-dir", default="build",
                     help="build directory, as BUILD in the Makefile")
    parser.addoption("--retros-img", default=None,
                     help="a RETROS.IMG for the whole-chain tests, as RETROS_IMG in the Makefile")
    parser.addoption("--mfboot-sys", default=None,
                     help="an MFBOOT.SYS for the whole-chain tests, as MFBOOT_SYS in the Makefile")
    parser.addoption("--chain-card", default=os.environ.get(CHAIN_CARD_VAR),
                     help="a card that boots the whole chain, as build/sd.img of "
                          "make sdimage CHAIN=1. ROBCO_CHAIN_CARD is the default")
    parser.addoption("--sfx-preview-log", default=None,
                     help="test_sfx_preview_log.py: where to save the serial log of the session")


def pytest_ignore_collect(collection_path, config):
    """test_sfx_preview_log.py runs only when it is given a log path, for
    make sfx-preview, so the suite neither skips it nor boots it."""
    if collection_path.name == "test_sfx_preview_log.py" and not config.getoption("--sfx-preview-log"):
        return True
    return None


@pytest.fixture(scope="session")
def build_dir(request):
    return os.path.join(ROOT, request.config.getoption("--build-dir"))


@pytest.fixture(scope="session")
def uos_image(robco_build, build_dir):
    """build/uos.img, the image `make all` also copies to build/UOS.SYS."""
    return robco_build(ROOT, flags=(f"BUILD={build_dir}",),
                       image=os.path.join(build_dir, "uos.img"))


@pytest.fixture(scope="session")
def uos_bytes(uos_image):
    with open(uos_image, "rb") as f:
        return f.read()


@pytest.fixture(scope="session")
def hooks_image(robco_build, build_dir):
    """A test build with UOS_TEST_HOOKS=1: the maintenance port can fault and panic.
    Never shipped."""
    out = os.path.join(build_dir, "testhooks")
    flags = (f"BUILD={out}", "EXTRA_CFLAGS=-DUOS_TEST_HOOKS=1")
    return robco_build(ROOT, flags=flags, image=os.path.join(out, "uos.img"))


@pytest.fixture(scope="session")
def kbd_names_image(robco_build, build_dir):
    """A test build whose screens name the keys of the matrix keyboard though no
    chip answers. It has the test hooks too. Never shipped."""
    out = os.path.join(build_dir, "kbdnames")
    flags = (f"BUILD={out}", "EXTRA_CFLAGS=-DUOS_TEST_HOOKS=1 -DUOS_TEST_KBD_NAMES=1")
    return robco_build(ROOT, flags=flags, image=os.path.join(out, "uos.img"))


@pytest.fixture(scope="session")
def tick_fail_image(robco_build, build_dir):
    """A test build where tick_init() reports a failure. Never shipped."""
    out = os.path.join(build_dir, "tickfail")
    flags = (f"BUILD={out}", "EXTRA_CFLAGS=-DUOS_TEST_TICK_FAIL=1")
    return robco_build(ROOT, flags=flags, image=os.path.join(out, "uos.img"))


@pytest.fixture(scope="session")
def early_fault_image(robco_build, build_dir):
    """A test build with an undefined instruction just after the exception hook,
    the first point where a panic can happen. Never shipped."""
    out = os.path.join(build_dir, "earlyfault")
    flags = (f"BUILD={out}", "EXTRA_CFLAGS=-DUOS_TEST_EARLY_FAULT=1")
    return robco_build(ROOT, flags=flags, image=os.path.join(out, "uos.img"))


@pytest.fixture(scope="session")
def chain1_image(robco_build, build_dir):
    """RobCo-Core's examples/chain1 with a framebuffer and an amber console. It
    enters the image the harness puts at 0x00200000: a trampoline to UOS."""
    out = os.path.join(build_dir, "chain1-fb")
    return robco_build(os.path.join(CORE, "examples", "chain1"),
                       flags=(f"BUILD={out}", "EXTRA_CFLAGS=-DCHAIN1_FB=1"),
                       image=os.path.join(out, "chain1.img"))


@pytest.fixture(scope="session")
def chain1_bad_image(robco_build, build_dir):
    """examples/chain1 that breaks the boot info CRC before the jump."""
    out = os.path.join(build_dir, "chain1-bad")
    return robco_build(os.path.join(CORE, "examples", "chain1"),
                       flags=(f"BUILD={out}", "EXTRA_CFLAGS=-DCHAIN1_BAD_BOOTINFO=1"),
                       image=os.path.join(out, "chain1.img"))


@pytest.fixture(scope="session")
def chain_images(request):
    """(RETROS.IMG, MFBOOT.SYS) for the whole chain, or a skip."""
    retros = request.config.getoption("--retros-img")
    mfboot = request.config.getoption("--mfboot-sys")
    if not retros or not mfboot:
        pytest.skip("RETROS_IMG and MFBOOT_SYS are not both set: no whole-chain test")
    for path in (retros, mfboot):
        assert os.path.isfile(path), f"{path} is missing"
    return retros, mfboot


@pytest.fixture
def chain_card(request, tmp_path):
    """A copy of the --chain-card card in the test's temp folder, or a skip."""
    card = request.config.getoption("--chain-card")
    if not card:
        pytest.skip(f"--chain-card and {CHAIN_CARD_VAR} are not set: no chain card test")
    assert os.path.isfile(card), f"{card} is missing"
    copy = tmp_path / "chain-sd.img"
    shutil.copyfile(card, copy)
    return str(copy)

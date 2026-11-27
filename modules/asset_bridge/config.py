def can_build(env, platform):
    # The UI is compiled only into editor builds (see SCsub); templates just get an empty module.
    return True


def configure(env):
    pass


def get_doc_classes():
    # The import window registers no scripting classes, only editor UI.
    return []


def get_doc_path():
    return "doc_classes"

def can_build(env, platform):
    # The importer is compiled only into editor builds (see SCsub); templates get an empty module.
    return True


def configure(env):
    pass


def get_doc_classes():
    return [
        "EditorSceneFormatImporterExtraMesh",
    ]


def get_doc_path():
    return "doc_classes"

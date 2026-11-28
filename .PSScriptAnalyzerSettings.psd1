@{
    Severity     = @('Error', 'Warning')
    ExcludeRules = @(
        # CLI build/verification scripts intentionally write colored status messages to stdout.
        'PSAvoidUsingWriteHost'
    )
}
